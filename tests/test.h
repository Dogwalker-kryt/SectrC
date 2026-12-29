#pragma once

#define _GNU_SOURCE
#include "../src/defs.h"
#include "../src/globals.h"
#include "../src/Debug/sectr_err.h"
#include "../src/disk/disk.h"
#include <errno.h>
#include <ftw.h>
#include <inttypes.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <linux/fs.h>

#define TEST_UNUSED __attribute__((unused))
#define TEST_MIB (1024ULL * 1024)
#define TEST_GIB (1024ULL * 1024 * 1024)
#define TEST_PATHS 16
#define MAX_FAKE_FDS 1024
#define FAKE_TEXT 128

#define CHECK(cond, ...) do { ++checks_run; if (!(cond)) { ++checks_failed; fprintf(stderr, "    FAIL  %s:%d  ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static uint32_t checks_run TEST_UNUSED;
static uint32_t checks_failed TEST_UNUSED;
static char test_dir[64] TEST_UNUSED;

static inline void err_reset(void) {
    err_val.errc = ERRC_ZERO;
    err_val.std_err_buff = NULL;
    err_val.err_buff[0] = '\0';
    err_val.file = NULL;
    err_val.line = 0;
    err_val.func = NULL;
}

/**
 * @brief True when the error slot holds @p code and its message contains @p text. Resets the slot either way.
 */
static inline bool err_is(int32_t code, const char *text) {
    const bool ok = err_val.errc == code && strstr(err_val.err_buff, text) != NULL;
    if (!ok) fprintf(stderr, "          error slot: code %d, \"%s\"\n", err_val.errc, err_val.err_buff);
    err_reset();
    return ok;
}


typedef struct {
    int32_t fd;
    int32_t saved;
    FILE *file;
} capture_t;

static inline void capture_start(capture_t *capture, int32_t fd) {
    fflush(stdout);
    fflush(stderr);
    capture->fd = fd;
    capture->file = tmpfile();
    capture->saved = dup(fd);
    if (!capture->file || capture->saved < 0 || dup2(fileno(capture->file), fd) < 0) {
        perror("capture");
        exit(2);
    }
}

/**
 * @brief Stops capturing and returns everything written to the fd meanwhile (malloc'd, free it).
 */
static inline char *capture_end(capture_t *capture) {
    fflush(stdout);
    fflush(stderr);
    dup2(capture->saved, capture->fd);
    close(capture->saved);

    fseek(capture->file, 0, SEEK_END);
    const long size = ftell(capture->file);
    rewind(capture->file);

    char *text = malloc((size_t)size + 1);
    if (!text) exit(2);
    const size_t got = fread(text, 1, (size_t)size, capture->file);
    text[got] = '\0';
    fclose(capture->file);
    return text;
}

/**
 * @brief Removes the bold, dim, gray and reset codes in place. They are printed even with --no-color, that is wanted.
 */
static inline char *drop_bold(char *text) {
    char *to = text;
    for (const char *from = text; *from;) {
        if (strncmp(from, "\033[1m", 4) == 0 || strncmp(from, "\033[2m", 4) == 0 || strncmp(from, "\033[0m", 4) == 0) from += 4;
        else if (strncmp(from, "\033[90m", 5) == 0) from += 5;
        else *to++ = *from++;
    }
    *to = '\0';
    return text;
}

static inline size_t count_of(const char *text, const char *needle) {
    size_t count = 0;
    for (const char *p = strstr(text, needle); p; p = strstr(p + strlen(needle), needle)) ++count;
    return count;
}


static inline const char *test_path(const char *name) {
    static char paths[TEST_PATHS][PATH_MAX];
    static uint32_t next;
    char *path = paths[next++ % TEST_PATHS];
    snprintf(path, PATH_MAX, "%s/%s", test_dir, name);
    return path;
}

static inline bool write_text(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    const size_t size = strlen(text);
    const bool ok = fwrite(text, 1, size, file) == size;
    return fclose(file) == 0 && ok;
}

static inline bool write_pattern(const char *path, uint64_t size, uint32_t seed) {
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    uint32_t x = seed;
    for (uint64_t i = 0; i < size; ++i) {
        x = x * 1103515245u + 12345u;
        fputc((int)((x >> 16) & 0xFF), file);
    }
    return fclose(file) == 0;
}

static inline char *read_text(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    rewind(file);
    char *text = malloc((size_t)size + 1);
    if (!text) exit(2);
    const size_t got = fread(text, 1, (size_t)size, file);
    text[got] = '\0';
    fclose(file);
    return text;
}

static inline uint64_t file_size(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 ? (uint64_t)st.st_size : 0;
}

static inline bool files_equal_at(const char *a, const char *b, uint64_t offset, uint64_t size) {
    static char buffer_a[64 * KiB], buffer_b[64 * KiB];
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    bool same = fa && fb && fseek(fa, (long)offset, SEEK_SET) == 0 && fseek(fb, (long)offset, SEEK_SET) == 0;

    for (uint64_t left = size; same && left > 0;) {
        const size_t chunk = left < sizeof(buffer_a) ? (size_t)left : sizeof(buffer_a);
        same = fread(buffer_a, 1, chunk, fa) == chunk && fread(buffer_b, 1, chunk, fb) == chunk && memcmp(buffer_a, buffer_b, chunk) == 0;
        left -= chunk;
    }
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return same;
}

static inline bool file_is_zero(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    int c;
    while ((c = fgetc(file)) == 0) {}
    fclose(file);
    return c == EOF;
}

static inline void feed_stdin(const char *text) {
    const char *path = test_path("stdin.txt");
    if (!write_text(path, text) || !freopen(path, "r", stdin)) {
        perror("stdin");
        exit(2);
    }
}


static Vec fake_vec;
static bool fake_root TEST_UNUSED = true;
static bool fake_disk_info_fails TEST_UNUSED;
static int32_t fake_open_errno TEST_UNUSED;
static bool fake_fd[MAX_FAKE_FDS];
static bool (*fake_ioctl_hook)(int32_t fd, unsigned long request, void *arg, int32_t *result);

typedef struct {
    int32_t calls;
    int32_t fail_errno[2];
    char source[PATH_MAX];
    char target[PATH_MAX];
    char type[32];
    char data[FAKE_TEXT];
    unsigned long flags;
} fake_mount_t;

static fake_mount_t fake_mount TEST_UNUSED;
static int32_t fake_umount_errno TEST_UNUSED;
static char fake_umount_target[PATH_MAX] TEST_UNUSED;

bool is_root(void) {
    return fake_root;
}

/**
 * @brief Adds a fake drive that the wrapped get_physical_disk_info hands out. Disks get the model "Test Disk".
 */
static inline drive_mt *fake_add(const char *name, const char *parent, const char *bus, const char *fstype, const char *label, const char *mountpoint, uint64_t size) {
    drive_mt drive;
    memset(&drive, 0, sizeof(drive));
    snprintf(drive.name, sizeof(drive.name), "%s", name);
    snprintf(drive.parent, sizeof(drive.parent), "%s", parent);
    snprintf(drive.bus, sizeof(drive.bus), "%s", bus);
    snprintf(drive.fstype, sizeof(drive.fstype), "%s", fstype);
    snprintf(drive.label, sizeof(drive.label), "%s", label);
    snprintf(drive.mountpoint, sizeof(drive.mountpoint), "%s", mountpoint);
    snprintf(drive.model, sizeof(drive.model), "%s", parent[0] ? "" : "Test Disk");
    snprintf(drive.type, sizeof(drive.type), "%s", parent[0] ? "partition" : "disk");
    snprintf(drive.status, sizeof(drive.status), "available");
    drive.size = size;
    if (!vec_add_element(&fake_vec, &drive)) exit(2);
    return (drive_mt *)vec_get(&fake_vec, fake_vec.element_count - 1);
}

static inline void fake_clear(void) {
    fake_vec.element_count = 0;
    fake_disk_info_fails = false;
    fake_root = true;
    fake_open_errno = 0;
    fake_ioctl_hook = NULL;
    memset(&fake_mount, 0, sizeof(fake_mount));
    fake_umount_errno = 0;
    fake_umount_target[0] = '\0';
    globals.bypass_security_code = false;
    globals.quick_erase = false;
    err_reset();
}

static inline bool is_fake_path(const char *path) {
    const size_t length = strlen(test_dir);
    return length > 0 && strncmp(path, test_dir, length) == 0;
}

static inline bool fd_path_is(int32_t fd, const char *path) {
    char link[64], target[PATH_MAX];
    snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
    const ssize_t length = readlink(link, target, sizeof(target) - 1);
    if (length < 0) return false;
    target[length] = '\0';
    return strcmp(target, path) == 0;
}

Vec *__real_get_physical_disk_info(Vec *vec);
int __real_open(const char *path, int flags, ...);
int __real_ioctl(int fd, unsigned long request, ...);
int __real_fstat(int fd, struct stat *st);

Vec *__wrap_get_physical_disk_info(Vec *vec) {
    if (fake_disk_info_fails) {
        ERR(ERRC_IOError, "Failed to enumerate block devices", "fake failure");
        return NULL;
    }
    for (uint32_t i = 0; i < fake_vec.element_count; ++i) {
        if (!vec_add_element(vec, vec_get(&fake_vec, i))) return NULL;
    }
    return vec;
}

int __wrap_open(const char *path, int flags, ...) {
    int mode = 0;
    if (flags & O_CREAT) {
        va_list args;
        va_start(args, flags);
        mode = va_arg(args, int);
        va_end(args);
    }

    if (strncmp(path, "/dev/", 5) == 0) {
        errno = EACCES;
        return -1;
    }
    if (is_fake_path(path) && fake_open_errno) {
        errno = fake_open_errno;
        return -1;
    }

    const int fd = __real_open(path, is_fake_path(path) ? flags & ~O_EXCL : flags, mode);
    if (fd >= 0 && fd < MAX_FAKE_FDS) fake_fd[fd] = is_fake_path(path);
    return fd;
}

int __wrap_ioctl(int fd, unsigned long request, ...) {
    va_list args;
    va_start(args, request);
    void *arg = va_arg(args, void *);
    va_end(args);

    if (fd < 0 || fd >= MAX_FAKE_FDS || !fake_fd[fd]) return __real_ioctl(fd, request, arg);

    int32_t result = 0;
    if (fake_ioctl_hook && fake_ioctl_hook(fd, request, arg, &result)) return result;

    struct stat st;
    if (request == BLKGETSIZE64 && __real_fstat(fd, &st) == 0) {
        *(uint64_t *)arg = (uint64_t)st.st_size;
        return 0;
    }
    if (request == BLKSSZGET) {
        *(int *)arg = 512;
        return 0;
    }
    if (request == BLKFLSBUF || request == BLKRRPART) return 0;

    errno = ENOTTY;
    return -1;
}

int __wrap_fstat(int fd, struct stat *st) {
    const int result = __real_fstat(fd, st);
    if (result == 0 && fd >= 0 && fd < MAX_FAKE_FDS && fake_fd[fd]) st->st_mode = (st->st_mode & ~(mode_t)S_IFMT) | S_IFBLK;
    return result;
}

int __wrap_mount(const char *source, const char *target, const char *type, unsigned long flags, const void *data) {
    const int32_t call = fake_mount.calls++;
    snprintf(fake_mount.source, sizeof(fake_mount.source), "%s", source);
    snprintf(fake_mount.target, sizeof(fake_mount.target), "%s", target);
    snprintf(fake_mount.type, sizeof(fake_mount.type), "%s", type);
    snprintf(fake_mount.data, sizeof(fake_mount.data), "%s", data ? (const char *)data : "");
    fake_mount.flags = flags;

    if (call < 2 && fake_mount.fail_errno[call]) {
        errno = fake_mount.fail_errno[call];
        return -1;
    }
    return 0;
}

int __wrap_umount(const char *target) {
    snprintf(fake_umount_target, sizeof(fake_umount_target), "%s", target);
    if (fake_umount_errno) {
        errno = fake_umount_errno;
        return -1;
    }
    return 0;
}


static int remove_entry(const char *path, const struct stat *st, int flag, struct FTW *ftw) {
    (void)st;
    (void)flag;
    (void)ftw;
    return remove(path);
}

static inline void test_init(void) {
    globals.no_log = true;
    globals.no_color = true;
    if (!freopen("/dev/null", "r", stdin)) exit(2);

    snprintf(test_dir, sizeof(test_dir), "/tmp/sectrc-XXXXXX");
    if (!mkdtemp(test_dir)) {
        perror("mkdtemp");
        exit(2);
    }
    if (!vec_init(&fake_vec, 8, sizeof(drive_mt))) exit(2);
}

static inline void test_cleanup(void) {
    vec_free(&fake_vec);
    if (strncmp(test_dir, "/tmp/sectrc-", 12) == 0) nftw(test_dir, remove_entry, 16, FTW_DEPTH | FTW_PHYS);
}

static inline int test_done(const char *name) {
    test_cleanup();
    printf("  %-14s %4" PRIu32 " checks   %s\n", name, checks_run, checks_failed ? "FAILED" : "ok");
    if (checks_failed) printf("  %-14s %4" PRIu32 " failed\n", "", checks_failed);
    return checks_failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
