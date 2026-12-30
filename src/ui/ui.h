#pragma once

#include "../defs.h"

extern const char *ui_program_name;

#define UI_TEXT_SIZE 24

/**
 * @brief A short text returned by value, so the caller needs no buffer: printf("%s", ui_size(bytes).text);
 *
 * Use it directly like that. A pointer to .text is only valid until the end of the statement.
 */
typedef struct {
    char text[UI_TEXT_SIZE];
} ui_text_t;

/**
 * @brief 2000398934016 -> "1.82 TiB"
 */
ui_text_t ui_size(uint64_t bytes);

/**
 * @brief "178 MiB/s"
 */
ui_text_t ui_rate(uint64_t bytes, double seconds);

/**
 * @brief "45s", "2m 05s" or "1h 10m"
 */
ui_text_t ui_duration(double seconds);

void ui_tilde_path(const char *path, char *buf, size_t buf_size);

/**
 * @brief "nvme" -> "NVMe", "ata" -> "SATA", "usb" -> "USB", "scsi" -> "SCSI", anything else unchanged.
 */
const char *ui_bus_label(const char *bus);


void ui_banner(void);

/**
 * @brief Starts a screen with its bold name. The rest of the line is up to the caller.
 */
void ui_title(const char *title);

void ui_section(const char *title);

/**
 * @brief Prints a disk name in the only accent color of the UI.
 */
void ui_disk(const char *name);

/**
 * @brief Prints " · text" with a gray dot, for the info next to a disk.
 */
void ui_info(const char *fmt, ...) __attribute__((format(printf, 1, 2)));


/**
 * @brief Green ✔ line for something that worked.
 */
void ui_ok(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/**
 * @brief Yellow ! line for something to look at.
 */
void ui_warn(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/**
 * @brief Red ✘ line for something broken. Errors of SectrC itself go through ERR().
 */
void ui_fail(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/**
 * @brief One line in @p color (GRAY, YELLOW, or "" for none). Shows up right away, so it can stand before slow work.
 */
void ui_note(const char *color, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

/**
 * @brief Like ui_note(), but indented to stand below another line.
 */
void ui_detail(const char *color, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

void ui_cancelled(void);


/**
 * @brief Prints the gray key of a "key  value" line, the caller prints the value.
 */
void ui_key(const char *key, size_t width);

/**
 * @brief Prints a whole "key  value" line.
 */
void ui_field(const char *key, size_t width, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

/**
 * @brief Prints the "├─" in front of a tree row, or "└─" for the last one.
 */
void ui_branch(bool last);

/**
 * @brief Prints @p text exactly @p width columns wide: filled with spaces, or cut with "…". Counts characters, not bytes.
 */
void ui_pad(const char *text, size_t width);

/**
 * @brief Prints how full something is, yellow from 80% and red from 90%. It is @p width + 5 columns wide.
 */
void ui_bar(double fraction, size_t width);
