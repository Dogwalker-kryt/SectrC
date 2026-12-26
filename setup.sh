#!/usr/bin/env bash
#
# SectrC setup: installs dependencies, builds, and installs `sectrc` for all users.
# Run it as your normal user, NOT with sudo. The build runs as you, and the script
# uses sudo itself for the steps that need root: installing packages, copying the
# binary to /usr/local/bin and creating /var/log/sectrc.
#
#   ./setup.sh               install dependencies, build, install to /usr/local/bin
#   ./setup.sh --skip-deps   build and install only
#   ./setup.sh --uninstall   remove /usr/local/bin/sectrc (keeps the log)
#   ./setup.sh --purge       remove /usr/local/bin/sectrc and the log
#
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")"

BIN_NAME="sectrc"
BIN_DIR="/usr/local/bin"
LOG_DIR="/var/log/sectrc"

# Older versions were installed here, as sectr
OLD_BIN="$HOME/.local/bin/sectr"
if [[ "${XDG_STATE_HOME:-}" == /* ]]; then OLD_LOG_DIR="$XDG_STATE_HOME/sectrc"; else OLD_LOG_DIR="$HOME/.local/state/sectrc"; fi

# ───────────────────────────── styling ─────────────────────────────
if [[ -t 1 && -z "${NO_COLOR:-}" ]]; then
    B=$'\e[1m'; D=$'\e[2m'; I=$'\e[3m'; R=$'\e[0m'
    RED=$'\e[38;5;203m'; GRN=$'\e[38;5;114m'; YLW=$'\e[38;5;221m'
    BLU=$'\e[38;5;75m';  MAG=$'\e[38;5;177m'; CYN=$'\e[38;5;80m'; GRY=$'\e[38;5;245m'
    G1=$'\e[38;5;51m'; G2=$'\e[38;5;45m'; G3=$'\e[38;5;39m'; G4=$'\e[38;5;63m'; G5=$'\e[38;5;99m'; G6=$'\e[38;5;135m'
    FANCY=1
else
    B=; D=; I=; R=; RED=; GRN=; YLW=; BLU=; MAG=; CYN=; GRY=; G1=; G2=; G3=; G4=; G5=; G6=
    FANCY=0
fi

OK="${GRN}${B}✔${R}"; FAIL="${RED}${B}✘${R}"; WARN="${YLW}${B}!${R}"; ARROW="${CYN}${B}➜${R}"

banner() {
    echo
    echo "  ${G1}${B}███████╗███████╗ ██████╗████████╗██████╗  ██████╗${R}"
    echo "  ${G2}${B}██╔════╝██╔════╝██╔════╝╚══██╔══╝██╔══██╗██╔════╝${R}"
    echo "  ${G3}${B}███████╗█████╗  ██║        ██║   ██████╔╝██║     ${R}"
    echo "  ${G4}${B}╚════██║██╔══╝  ██║        ██║   ██╔══██╗██║     ${R}"
    echo "  ${G5}${B}███████║███████╗╚██████╗   ██║   ██║  ██║╚██████╗${R}"
    echo "  ${G6}${B}╚══════╝╚══════╝ ╚═════╝   ╚═╝   ╚═╝  ╚═╝ ╚═════╝${R}"
    echo
    echo "  ${D}${I}Linux disk tool  ·  setup${R}  ${GRY}${VERSION}${R}"
    echo "  ${GRY}──────────────────────────────────────────────────${R}"
}

STEP=0; STEPS=4
step() { STEP=$((STEP + 1)); echo; echo "  ${MAG}${B}[$STEP/$STEPS]${R} ${B}$1${R}"; }
info() { echo "        ${GRY}$1${R}"; }
ok()   { echo "    $OK  $1"; }
warn() { echo "    $WARN  $1"; }
die()  { echo; echo "    $FAIL  ${RED}${B}$1${R}"; [[ -n "${2:-}" ]] && echo "        ${GRY}$2${R}"; echo; exit 1; }

LOG_FILE=$(mktemp -t sectrc-setup.XXXXXX)
trap 'rm -f "$LOG_FILE"; [[ $FANCY == 1 ]] && printf "\e[?25h"' EXIT

# run "message" cmd...  -> runs cmd with a spinner, output goes to $LOG_FILE
run() {
    local msg=$1; shift
    if [[ $FANCY == 0 ]]; then
        echo "    ... $msg"
        "$@" >>"$LOG_FILE" 2>&1 || { tail -n 25 "$LOG_FILE" | sed 's/^/        /'; die "$msg failed"; }
        ok "$msg"; return
    fi

    "$@" >>"$LOG_FILE" 2>&1 &
    local pid=$! i=0 start=$SECONDS
    local frames=(⠋ ⠙ ⠹ ⠸ ⠼ ⠴ ⠦ ⠧ ⠇ ⠏)
    printf '\e[?25l'
    while kill -0 "$pid" 2>/dev/null; do
        printf "\r    ${CYN}${B}%s${R}  %s ${GRY}%ds${R}  " "${frames[i++ % ${#frames[@]}]}" "$msg" $((SECONDS - start))
        sleep 0.08
    done
    printf '\e[?25h'
    if wait "$pid"; then
        printf "\r\e[K    %s  %s ${GRY}%ds${R}\n" "$OK" "$msg" $((SECONDS - start))
    else
        printf "\r\e[K    %s  ${RED}${B}%s${R}\n\n" "$FAIL" "$msg"
        echo "        ${B}Last output:${R}"
        tail -n 25 "$LOG_FILE" | sed "s/^/        ${GRY}│${R} /"
        die "$msg failed"
    fi
}

SUDO=()
need_sudo() {
    [[ $EUID -eq 0 || ${#SUDO[@]} -gt 0 ]] && return
    command -v sudo >/dev/null || die "sudo is required to $1" "Or run this script as root"
    echo "        ${YLW}${B}sudo${R}${YLW} needs your password to $1:${R}"
    sudo -v || die "sudo authentication failed"
    SUDO=(sudo)
}

# Only removes the log itself and the folder if it is empty then.
remove_log() {
    local dir=$1; shift
    if "$@" test -d "$dir"; then "$@" rm -f "$dir/log.txt"; "$@" rmdir --ignore-fail-on-non-empty "$dir"; ok "Removed the log in ${B}$dir${R}"; else info "No log in $dir"; fi
}

usage() {
    sed -n '3,12p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
}

# ───────────────────────────── arguments ─────────────────────────────
SKIP_DEPS=0; MODE=install
for arg in "$@"; do
    case "$arg" in
        --skip-deps) SKIP_DEPS=1 ;;
        --uninstall) MODE=uninstall ;;
        --purge)     MODE=purge ;;
        -h|--help)   usage ;;
        *) die "Unknown option: $arg" "Run ./setup.sh --help" ;;
    esac
done

# With sudo the whole build would run as root and leave files here that you can't change.
if [[ $EUID -eq 0 && "${SUDO_USER:-root}" != root ]]; then
    die "Please run this without sudo: ./setup.sh $*" "It asks for your password itself when it needs root"
fi

VERSION=$(git describe --tags --always --dirty 2>/dev/null || echo development)
banner

# ───────────────────────────── uninstall ─────────────────────────────
if [[ $MODE != install ]]; then
    STEPS=1; step "Uninstalling"
    need_sudo "uninstall $BIN_NAME"
    if [[ -e "$OLD_BIN" ]]; then rm -f "$OLD_BIN"; ok "Removed ${B}$OLD_BIN${R}"; fi
    if [[ -e "$BIN_DIR/$BIN_NAME" ]]; then "${SUDO[@]}" rm -f "$BIN_DIR/$BIN_NAME"; ok "Removed ${B}$BIN_DIR/$BIN_NAME${R}"; else info "$BIN_DIR/$BIN_NAME is not installed"; fi
    if [[ $MODE == purge ]]; then
        remove_log "$LOG_DIR" "${SUDO[@]}"
        remove_log "$OLD_LOG_DIR"
    else
        info "The log is kept in $LOG_DIR (use --purge to remove it)"
    fi
    echo; echo "  ${GRN}${B}Done.${R}"; echo
    exit 0
fi

# ───────────────────────────── 1. system check ─────────────────────────────
step "Checking your system"

[[ "$(uname -s)" == Linux ]] || die "SectrC only runs on Linux" "Detected: $(uname -s)"
[[ -f Makefile && -d src ]] || die "Run this script from the SectrC repository" "Makefile or src/ not found in $(pwd)"

DISTRO="unknown"
[[ -r /etc/os-release ]] && DISTRO=$(. /etc/os-release && echo "${PRETTY_NAME:-$ID}")
ok "System    ${B}$DISTRO${R} ${GRY}($(uname -m))${R}"

PM=""
for candidate in apt-get dnf pacman zypper; do
    if command -v "$candidate" >/dev/null 2>&1; then PM=$candidate; break; fi
done
if [[ -n $PM ]]; then ok "Packages  ${B}$PM${R}"; else warn "No supported package manager found"; fi

# ───────────────────────────── 2. dependencies ─────────────────────────────
step "Installing dependencies"

have_deps() {
    command -v gcc >/dev/null && command -v make >/dev/null &&
    command -v pkg-config >/dev/null && pkg-config --exists libcrypto libudev blkid
}

if [[ $SKIP_DEPS == 1 ]]; then
    info "Skipped (--skip-deps)"
elif have_deps; then
    ok "gcc, make, OpenSSL, libudev, libblkid already installed"
else
    case "$PM" in
        apt-get) PKGS=(build-essential pkg-config libssl-dev libudev-dev libblkid-dev)
                 INSTALL=(apt-get install -y "${PKGS[@]}"); REFRESH=(apt-get update) ;;
        dnf)     PKGS=(gcc make pkgconf-pkg-config openssl-devel systemd-devel libblkid-devel)
                 INSTALL=(dnf install -y "${PKGS[@]}"); REFRESH=() ;;
        pacman)  PKGS=(base-devel pkgconf openssl systemd-libs util-linux-libs)
                 INSTALL=(pacman -S --needed --noconfirm "${PKGS[@]}"); REFRESH=() ;;
        zypper)  PKGS=(gcc make pkg-config libopenssl-devel libudev-devel libblkid-devel)
                 INSTALL=(zypper --non-interactive install "${PKGS[@]}"); REFRESH=() ;;
        *) die "Cannot install dependencies automatically" "Install gcc, make, pkg-config and the OpenSSL, libudev and libblkid dev packages, then run ./setup.sh --skip-deps" ;;
    esac

    info "Packages: ${PKGS[*]}"
    need_sudo "install packages"
    [[ ${#REFRESH[@]} -gt 0 ]] && run "Refreshing package lists" "${SUDO[@]}" "${REFRESH[@]}"
    run "Installing ${#PKGS[@]} packages with $PM" "${SUDO[@]}" "${INSTALL[@]}"
    have_deps || die "Dependencies still missing after install" "Check the packages above and run ./setup.sh --skip-deps"
fi

# ───────────────────────────── 3. build ─────────────────────────────
step "Building SectrC"

JOBS=$(nproc 2>/dev/null || echo 2)
run "Cleaning old build"   make clean
run "Compiling and linking ${GRY}($JOBS jobs)${R}" make sectrc NATIVE=1 -j"$JOBS"
[[ -x ./sectrc ]] || die "Build finished but ./sectrc was not produced"
ok "Binary    ${B}$(du -h sectrc | cut -f1)${R}  ${GRY}$(./sectrc --no-color --version)${R}"

# ───────────────────────────── 4. install ─────────────────────────────
step "Installing"

need_sudo "install to $BIN_DIR"
"${SUDO[@]}" install -d -m 755 "$BIN_DIR"
"${SUDO[@]}" install -m 755 sectrc "$BIN_DIR/$BIN_NAME"
"${SUDO[@]}" install -d -m 700 "$LOG_DIR"
ok "Installed ${B}$BIN_DIR/$BIN_NAME${R}"
ok "Log file  ${B}$LOG_DIR/log.txt${R}"

# The shell may search ~/.local/bin first and would keep starting the old version.
if [[ -e "$OLD_BIN" ]]; then rm -f "$OLD_BIN"; ok "Removed the old version in ${B}$OLD_BIN${R}"; fi
if [[ -e "$OLD_LOG_DIR/log.txt" ]]; then info "Your old log is still in $OLD_LOG_DIR"; fi

PATH_OK=1
case ":$PATH:" in *":$BIN_DIR:"*) ;; *) PATH_OK=0 ;; esac

# ───────────────────────────── summary ─────────────────────────────
# Pads by visible characters (printf %-Ns counts bytes, which breaks on ✔ and ~ paths).
pad() { local n=$(( $2 - ${#1} )); (( n < 0 )) && n=0; printf '%s%*s' "$1" "$n" ''; }
row() { echo "  ${GRN}│${R}  ${GRY}$(pad "$1" 10)${R}${B}$(pad "$2" 36)${R}  ${GRN}│${R}"; }
echo
echo "  ${GRN}╭──────────────────────────────────────────────────╮${R}"
echo "  ${GRN}│${R}  ${GRN}${B}$(pad "✔  SectrC is installed!" 46)${R}  ${GRN}│${R}"
echo "  ${GRN}├──────────────────────────────────────────────────┤${R}"
row "version" "$VERSION"
row "binary"  "$BIN_DIR/$BIN_NAME"
row "log"     "$LOG_DIR/log.txt"
echo "  ${GRN}╰──────────────────────────────────────────────────╯${R}"
echo

if [[ $PATH_OK == 0 ]]; then
    warn "${B}$BIN_DIR${R} is not in your PATH, start it with ${B}$BIN_DIR/$BIN_NAME${R}"
    echo
fi

echo "  ${ARROW} Try it:  ${B}${CYN}$BIN_NAME --help${R}"
echo "  ${ARROW} Disks:   ${B}${CYN}$BIN_NAME --list${R}"
echo
