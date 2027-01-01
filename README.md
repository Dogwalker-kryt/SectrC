# SectrC

[![Build & Release](https://github.com/Dogwalker-kryt/SectrC/actions/workflows/build-and-release.yml/badge.svg)](https://github.com/Dogwalker-kryt/SectrC/actions/workflows/build-and-release.yml)
[![Latest release](https://img.shields.io/github/v/release/Dogwalker-kryt/SectrC?sort=semver)](https://github.com/Dogwalker-kryt/SectrC/releases/latest)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

**SectrC** is a small, fast Linux command-line tool for inspecting and managing disks and partitions, written in plain C.
It is a lightweight rewrite of [Sectr-ctl](https://github.com/Dogwalker-kryt/Sectr-ctl) that focuses on the terminal: no GUI and no TUI.

<p align="center">
  <img src="docs/images/clone.gif" width="720" alt="Cloning a USB stick with sectrc --clone">
</p>

> [!WARNING]
> SectrC is in **early development**. `--overwrite`, `--clone` and `--flash-iso` **permanently destroy all data** on the target, and they are new and not widely tested.
> They refuse mounted devices and ask before they start, but always check the device names and keep backups.

---

## Features

| Feature | Command | Status |
|---|---|---|
| List disks and partitions (model, vendor, bus, serial, size, filesystem, UUID, label, mountpoint) | `sectrc --list` | ✅ |
| Filter the list to one disk or partition | `sectrc --list sda` | ✅ |
| SHA-256 fingerprint of a drive's metadata | `sectrc --fingerprint nvme0n1` | ✅ |
| Built-in log viewer and log cleaner | `sudo sectrc --view-logs`, `sudo sectrc --clear-logs` | ✅ |
| I/O statistics of a disk or partition since boot | `sectrc --info sda` | ✅ |
| SMART health of SATA and NVMe disks, with a verdict | `sudo sectrc --health nvme0n1` | ✅ |
| Mount and unmount a partition | `sudo sectrc --mount sdb1 /mnt/usb`, `sudo sectrc --umount /mnt/usb` | ✅ |
| Erase a disk or partition (secure discard, discard or zero fill) and check that it is really zero | `sudo sectrc --overwrite sdb` | ✅ |
| Quick erase: only the partition table and the filesystems | `sudo sectrc --overwrite sdb --quick` | ✅ |
| Clone a disk or partition onto another one | `sudo sectrc --clone sdb sdc` | ✅ |
| Clone a disk or partition to an image file | `sudo sectrc --clone sdb backup.img` | ✅ |
| Write an ISO to a USB stick, then verify it | `sudo sectrc --flash-iso linux.iso sdb` | ✅ |
| Read the partition table (MBR and GPT) straight from the disk | `sudo sectrc --part-table /dev/sda` | ✅ |
| Hex dump of 512 bytes from any place on a disk | `sudo sectrc --hex /dev/sda 512` | ✅ |
| Measure the read and write speed of a disk | `sudo sectrc --speed /dev/sdb` | ✅ |
| More operations from Sectr-ctl (formatting, encryption, …) | — | 🚧 planned |

## Screenshots

All drives, serial numbers and values in these pictures are made up. Regenerate them with `scripts/screenshots/generate.sh`.

**`sectrc --list`**: every disk and partition with usage bars

<img src="docs/images/list.png" width="640" alt="sectrc --list showing disks and partitions as a tree">

**`sectrc --health`**: SMART health of NVMe and SATA disks

<img src="docs/images/health-ok.png" width="600" alt="sectrc --health on a healthy NVMe disk">

<details>
<summary>More: a failing SATA disk and I/O statistics</summary>

<img src="docs/images/health-failing.png" width="640" alt="sectrc --health on a failing SATA disk">

<img src="docs/images/info.png" width="600" alt="sectrc --info showing I/O statistics since boot">

</details>

## Quick start

### Install with the setup script (recommended)

```sh
git clone https://github.com/Dogwalker-kryt/SectrC.git
cd SectrC
./setup.sh
```

> [!NOTE]
> Run it as your normal user, **not** with `sudo ./setup.sh`. The script uses `sudo` itself (and asks for your password) for the steps that need root: installing packages, copying the binary to `/usr/local/bin` and creating `/var/log/sectrc`. The build runs without root.

The script:

1. detects your distro and installs the build dependencies (apt, dnf, pacman or zypper)
2. compiles and links SectrC
3. installs the binary as **`/usr/local/bin/sectrc`**
4. creates the log folder **`/var/log/sectrc/`**
5. removes an older version from `~/.local/bin/sectr`, if there is one

| Option | What it does |
|---|---|
| `./setup.sh --skip-deps` | Build and install only, without touching system packages |
| `./setup.sh --uninstall` | Remove `/usr/local/bin/sectrc`, keep the log |
| `./setup.sh --purge` | Remove the binary **and** the log |

### Install the .deb (Debian / Ubuntu)

For Ubuntu 24.04 or newer and Debian 13 or newer, x86-64. Download `sectrc_<version>_amd64.deb` from the [latest release](https://github.com/Dogwalker-kryt/SectrC/releases/latest), then:

```sh
sudo apt install ./sectrc_*_amd64.deb
```

This also installs the libraries it needs. Remove it with `sudo apt remove sectrc`, or with `sudo apt purge sectrc` to delete the log too.

> [!NOTE]
> Use either the `.deb` or `setup.sh`, not both. The package installs to `/usr/bin`, and your shell usually finds the version from `setup.sh` in `/usr/local/bin` first. Run `./setup.sh --uninstall` before you switch to the `.deb`.

### Download a release

Prebuilt Linux x86-64 binaries are attached to every [release](https://github.com/Dogwalker-kryt/SectrC/releases):

```sh
tar -xzf sectrc-v*-linux-x86_64.tar.gz
./sectrc --help
```

You still need the runtime libraries: `libssl`, `libudev` and `libblkid`. Most desktop distributions already have them.

> [!TIP]
> The prebuilt binaries and the `.deb` run on every x86-64 CPU. `./setup.sh` builds SectrC for exactly your CPU, so it can use AVX2 if you have it.

### Build from source

**Dependencies** (Debian / Ubuntu):

```sh
sudo apt install build-essential libssl-dev libudev-dev libblkid-dev
```

<details>
<summary>Fedora / Arch</summary>

```sh
# Fedora
sudo dnf install gcc make openssl-devel systemd-devel libblkid-devel
# Arch
sudo pacman -S base-devel openssl systemd-libs util-linux-libs
```
</details>

**Build:**

```sh
git clone https://github.com/Dogwalker-kryt/SectrC.git
cd SectrC
make sectrc     # builds ./sectrc
./sectrc --version
```

| Make target | What it does |
|---|---|
| `make sectrc` | Optimized build → `./sectrc` |
| `make sectrc NATIVE=1` | Build for exactly your CPU, may not run on others (`setup.sh` uses this) |
| `make` | The same build under the short development name → `./ox` |
| `make debug` | Debug build with symbols, `-O0` → `./ox_debug` |
| `make run` / `make run_debug` | Build, then run |
| `make deb` | Build the Debian package → `./sectrc_<version>_<arch>.deb` |
| `make version` | Print the version that will be built into the binary |
| `make test` | Build everything with ASan + UBSan and run all tests (fake drives only, needs no root) |
| `make test-bugs` | Check the known bugs; it fails until they are fixed |
| `make clean` | Delete all build output |

## Usage

```text
sectrc [options]

  --help             -h                    Show the help message
  --version          -v                    Show the current version
  --no-color         -nc                   Disable colored output
  --no-log           -nl                   Disable logging
  --stand-alone      -sa                   Disable config loading and logging (must be the first argument)
  --no-config        -ncfg                 Disable config loading (must be the first argument)
  --no-confirm       -y                    Skip the "are you sure" questions
  --quick            -qk                   With --overwrite: only clear the partition table and the filesystems
  --examples         -e                    Show the help with examples (-h -e)
  --view-logs        -vl    [lines]        Show the log, all lines or the last N (root)
  --clear-logs       -cl                   Clear the log file (root)
  --list             -l     [disk-name]    List disks, or only one disk / partition
  --fingerprint      -fp    <disk-name>    Show a SHA-256 fingerprint of a drive
  --info             -i     <disk-name>    Show I/O statistics since boot
  --health           -hl    <disk-name>    Show SMART health of a SATA or NVMe disk (root)
  --mount            -mnt   <disk> <dest>  Mount a partition at a folder (root)
  --umount           -umnt  <path>         Unmount a folder (root)
  --overwrite        -ow    <disk-name>    Erase all data on a disk or partition (root)
  --clone            -cp    <src> <dest>   Copy a disk or partition onto another one, or to a new .img file (root)
  --flash-iso        -iso   <iso> <disk>   Write an ISO to a disk and verify it (root)
  --part-table       -pt    <disk-name>    Show the partition table of a disk (root)
  --speed            -s     <disk-name>    Measure the read and write speed of a disk (root)
  --hex              -hx    <disk> [byte]  Show 512 bytes of a disk in hex, from byte 0 or from this byte (root)
```

> [!IMPORTANT]
> `--stand-alone` / `-sa` and `--no-config` / `-ncfg` only work as the **first** argument, because the config is loaded before the other options are parsed.
> Use one of them at a time; anywhere else on the command line it has no effect.
>
> ```sh
> sectrc -sa --list        # works: no config, no logging
> sectrc --list -sa        # does NOT work: the config is still loaded
> ```

Values come after the option, separated by spaces. `<value>` is required, `[value]` is optional.
With two values the order matters: `--clone sdb sdc` copies `sdb` onto `sdc` and replaces what was on `sdc`.
A single value can also be written with `=`: `--list=sda`.
Options are handled from left to right, so `-y` has to come **before** the operation: `sudo ./sectrc -y -ow sdb`. Only `--quick` and `--examples` work in any place.
You can give device names with or without `/dev/` (`sda1` and `/dev/sda1` both work). Only `--part-table`, `--speed` and `--hex` need the full path for now.

### Examples

```sh
# Every disk and partition
./sectrc --list

# Only nvme0n1 and its partitions
./sectrc -l nvme0n1

# Fingerprint a drive
./sectrc --fingerprint /dev/sda

# SMART health of a disk
sudo ./sectrc --health nvme0n1

# Mount a USB stick and unmount it again
sudo ./sectrc --mount sdb1 /mnt/usb
sudo ./sectrc --umount /mnt/usb

# Erase sdb, or clone sdb onto sdc (both ask first)
sudo ./sectrc --overwrite sdb
sudo ./sectrc --clone sdb sdc

# Save sdb as an image file, and write it back later (both ask first)
sudo ./sectrc --clone sdb backup.img
sudo ./sectrc --flash-iso backup.img sdb

# Only make sdb look empty, takes about a second (old files can still be recovered)
sudo ./sectrc --overwrite sdb --quick

# Write an ISO to a USB stick (asks first)
sudo ./sectrc --flash-iso linux.iso sdb

# Show the partition table of a disk
sudo ./sectrc --part-table /dev/nvme0n1

# Show the GPT header in hex, it starts at byte 512
sudo ./sectrc --hex /dev/nvme0n1 512

# Measure how fast sdb is (asks before it tests writing)
sudo ./sectrc --speed /dev/sdb

# Show the last 20 log lines
sudo ./sectrc -vl 20
```

> [!NOTE]
> If `sudo` can't find `sectrc`, use the full path: `sudo /usr/local/bin/sectrc --health nvme0n1`

### Destructive operations

- `--overwrite` uses the first method the device supports: secure discard, discard, then writing zeros. After a discard it reads the whole disk back, and if something isn't zero, it goes on to the next method. Writing zeros checks every 64 MiB right after writing them. A plain **discard does not guarantee** that the old data is gone; it depends on the drive.
- `--overwrite sdb --quick` only clears the first and last 1 MiB of the disk and of every partition on it. The disk looks empty afterwards and it takes about a second, but **the old files can still be recovered**. Use it to reuse a disk, not to give it away.
- `--clone` needs a target that is at least as big as the source. Afterwards both have the same UUIDs.
- `--clone sdb backup.img` creates a new image file instead, if the target ends in `.img` or `.bin`. The file gets as big as the whole disk, so that much space has to be free. An existing file is never overwritten, and only root can read the new one. To write it back, use `--flash-iso backup.img sdb`. That needs an image of a disk with a partition table (MBR or GPT), so it usually doesn't work for a single partition.
- `--flash-iso` copies the ISO byte for byte onto the disk, then reads it back and compares it. It only takes ISOs with a boot sector for USB, like most Linux ISOs. Windows ISOs usually need a special tool.
- All of them refuse devices that are mounted or otherwise in use, and they refuse to run without a terminal to ask on unless you pass `-y`.

### Listing

`sectrc --list` shows every disk as a tree, with a usage bar for each mounted partition. The bar turns yellow at 80% and red at 90% (made-up values):

```text
  sda · Samsung_SSD_870 · 931 GiB
    SATA · ATA · serial S6PXNM0T123456
       NAME         FS          SIZE  MOUNT          USAGE
    ├─ sda1         vfat     512 MiB  /boot/efi      ░░░░░░░░░░░░   2%
    ├─ sda2         ext4     914 GiB  /              ███████░░░░░  58%
    └─ sda3         swap    16.0 GiB  [swap]

  1 disk · 3 partitions   ·   sectrc -l <name> for details
```

`sectrc --list sda2` shows a detail card:

```text
  /dev/sda2 · partition of sda
    ──────────────────────────────────────────────────
    Size         914 GiB  (981394882560 bytes)
    Filesystem   ext4
    Label        -
    UUID         0b1c2d3e-4f50-6172-8394-a5b6c7d8e9f0
    Mounted on   /
    Usage        ████████████░░░░░░░░  58%  521 GiB used of 899 GiB
    Model        Samsung_SSD_870
    ...
```

Colors are turned off automatically when the output is piped or redirected, or when `NO_COLOR` is set. Bold text stays.

> Some fields, such as filesystem probing on unmounted devices, may need `sudo`.

### Partition table

`sectrc --part-table` reads the MBR or GPT from the disk itself instead of asking the kernel. It only reads and never writes (made-up values):

```text
  /dev/sda · GPT · 2 partitions
       TYPE               NAME                    START        END       SIZE
    ├─ EFI                EFI                  1.00 MiB    513 MiB    512 MiB
    └─ Linux              root                  513 MiB    931 GiB    930 GiB
```

For a GPT it also checks the CRC32 of the partition list. If it doesn't match, SectrC stops with an error instead of showing a broken table. Only disks with 512-byte sectors work for now.

### Hex dump

`sectrc --hex` shows 512 bytes of a disk, like `hexdump -C`. The number after the disk is the byte where it starts, `512` or `0x200` both work. Without a number it starts at byte 0. On a disk with 512-byte sectors, 0 is the MBR and 512 is the GPT header. It only reads and never writes. This is the start of `--hex /dev/sda 512` (made-up values):

```text
00000200  45 46 49 20 50 41 52 54  00 00 01 00 5c 00 00 00  |EFI PART....\...|
00000210  c3 ce 20 25 00 00 00 00  01 00 00 00 00 00 00 00  |.. %............|
00000220  af 6d 70 74 00 00 00 00  22 00 00 00 00 00 00 00  |.mpt....".......|
...
```

### Speed

`sectrc --speed` reads from the disk for up to 10 seconds and shows the speed in MiB/s. It asks if it should test writing too: that test reads up to 256 MiB from the start of the disk and writes the same data back, so your files stay the same. Don't unplug the disk while it runs. With `-y` it tests writing without asking. The disk must not be in use, so unmount it first.

## Config file

SectrC reads **`~/.config/sectrc/config.conf`** at every start. With `sudo` it uses the file of the user who ran `sudo`. There are two settings, both are `false` by default:

```ini
# true, false, 1 or 0
no_color = false
no_log = false
```

They do the same as `--no-color` and `--no-log`. If the file is missing, SectrC prints a warning at every start. An empty file is enough to stop that:

```sh
mkdir -p ~/.config/sectrc && touch ~/.config/sectrc/config.conf
```

## Logging

With `sudo`, SectrC keeps a log in **`/var/log/sectrc/log.txt`**: erasing, cloning, mounting and all errors.
Only root can read or change that folder, so no other program can tamper with the log. Runs without `sudo` are not logged.
The folder is created automatically. If the log file can't be opened, SectrC prints a warning and runs without logging.

Read the log with `sudo sectrc --view-logs` and clear it with `sudo sectrc --clear-logs`.

## Versioning

You never change version numbers by hand. Versions come from **git tags**, and CI creates the tags for you.

1. Each push to `master` runs the [Build & Release](.github/workflows/build-and-release.yml) workflow.
2. If the build and all tests pass, [`scripts/next-version.sh`](scripts/next-version.sh) looks at the commit messages since the last tag and picks the next [semantic version](https://semver.org):

   | Commit message | Bump | Example |
   |---|---|---|
   | `feat: …` / `feat(list): …` | minor | `v0.3.2` → `v0.4.0` |
   | `feat!: …` or `BREAKING CHANGE:` in the body | major (minor while below `1.0.0`) | `v1.4.0` → `v2.0.0` |
   | anything else (`fix: …`, `refactor: …`, `spinner`, …) | patch | `v0.3.2` → `v0.3.3` |

3. CI creates the tag, builds `sectrc` with that version built in, and publishes a GitHub Release with the binary, the `.deb` and generated release notes.

To push without releasing, add `[no release]` to the message of the **last** commit you push. The workflow only looks at that one.

For local builds, `make` runs `git describe` to get the version, so `sectrc --version` prints something like:

- `v0.4.0`: built exactly from a release tag
- `v0.4.0-3-g1a2b3c4`: three commits after `v0.4.0`
- `…-dirty`: built with uncommitted changes

Run `git fetch --tags` after a release so your local builds see the new tag.

## Project layout

```text
src/
├── main.c            # entry point and CLI option table
├── arg_parser/       # small table-driven argument parser
├── config/           # config file
├── bytes/            # little endian reader, CRC32 and the zero check (AVX2 or scalar)
├── disk/             # finding, opening and matching disks, shared by all operations
├── list_drives/      # --list
├── fingerprint/      # --fingerprint (OpenSSL SHA-256)
├── io_stats/         # --info
├── disk_health/      # --health (SMART)
├── mount/            # --mount and --umount
├── overwriter/       # --overwrite
├── clone/            # --clone
├── write_iso/        # --flash-iso
├── ptreader/         # --part-table (MBR and GPT)
├── hex/              # --hex
├── speed/            # --speed
├── security/         # root check and confirmation prompt
├── ui/               # shared terminal output
├── Debug/            # error codes, ERR()/PERR() and the log
├── vector/           # generic growable array
├── path/             # path_t (path + open file)
└── spinner/          # threaded "Running..." spinner
tests/                # make test: one program per module, fake drives, cli_test.sh
docs/images/          # README pictures
scripts/screenshots/  # generates the README pictures
scripts/build-deb.sh  # make deb
scripts/next-version.sh
.github/workflows/build-and-release.yml
```

## Contributing

Bug reports, ideas and code are welcome.

- [CONTRIBUTING.md](CONTRIBUTING.md): how to report a bug or send code
- [CODE_RULES.md](CODE_RULES.md): how the code should look
- [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md): how we treat each other

## Relationship to Sectr-ctl

SectrC is an independent rewrite of [Sectr-ctl](https://github.com/Dogwalker-kryt/Sectr-ctl) by the same author. It shares the goal of safer Linux disk workflows (validation, confirmations, logging), but it was written from scratch and is **not** a fork or a drop-in replacement. Options and behavior may differ.

The two projects have different licenses: Sectr-ctl uses **GPL-3.0**, and SectrC uses **Apache-2.0**.

## License

Apache License 2.0. See [LICENSE](LICENSE).
