#!/usr/bin/env bash
# Runs the real program with its own HOME, so your log and config are never touched.
# Destructive options only get device names that do not exist, so nothing is written even as root.
#
#   tests/cli_test.sh <path to the sectrc binary>
set -u

BIN=$(realpath "$1")
WORK=$(mktemp -d /tmp/sectrc-cli-XXXXXX)
CONFIG="$WORK/home/.config/sectrc/config.conf"
LOG="$(dirname "$BIN")/log/log.txt"
NAME=sectrc-test-nonexistent

export HOME="$WORK/home" NO_COLOR=1
mkdir -p "$(dirname "$CONFIG")"
printf 'no_log=false\n' > "$CONFIG"

passed=0
failed=0

expect() {
    local want_exit=$1 want_text=$2
    shift 2
    local out code
    out=$("$BIN" "$@" 2>&1)
    code=$?
    if [[ $code -eq $want_exit && $out == *"$want_text"* ]]; then
        passed=$((passed + 1))
    else
        failed=$((failed + 1))
        printf '    FAIL  ox %s: exit %s (expected %s), wanted "%s" in:\n%s\n' "$*" "$code" "$want_exit" "$want_text" "$(sed 's/^/          /' <<< "$out")"
    fi
}

expect 0 "SectrC" -v
expect 0 "OPTIONS" -h
expect 0 "USAGE"
expect 0 "EXAMPLES" -h -e
expect 0 "EXAMPLES" -e -h
expect 0 "EXAMPLES" --examples
expect 1 "Missing value for option: '-ow'" -ow -e
if "$BIN" -h | grep -q EXAMPLES; then
    failed=$((failed + 1))
    echo "    FAIL  ox -h: shows the examples without -e"
else
    passed=$((passed + 1))
fi
expect 0 "" -l
expect 1 "Unknown option: '-q'" -q
expect 1 "cannot be empty" --list=
expect 1 "does not take a value" --version=1
expect 1 "Missing value for option: '-fp'" -fp
expect 1 "non-negative line count" -vl abc
expect 1 "No disk or partition matched '$NAME'" -l "$NAME"
expect 1 "No disk or partition named '$NAME'" -i "$NAME"
expect 1 "$NAME" -fp "$NAME"
expect 1 "" -ow "$NAME"
expect 1 "" -ow "$NAME" --quick
expect 1 "" -qk -ow "$NAME"
expect 1 "Missing value for option: '-ow'" -ow --quick
expect 0 "OPTIONS" --quick
expect 1 "" -cp "$NAME:$NAME-2"
expect 1 "" -hl "$NAME"
expect 1 "" -mnt "$NAME:$WORK/mnt"
expect 1 "" -umnt "$WORK/not-mounted"

expect 1 "logging is turned off" -sa -vl
expect 1 "logging is turned off" -nc -sa -vl
expect 1 "logging is turned off" -nc -sa -cl

# The test build logs to its own folder, never to /var/log/sectrc
if [[ $EUID -eq 0 ]]; then
    expect 0 "No disk or partition matched '$NAME'" -vl
    expect 0 "Log cleared" -cl
    expect 0 "The log is empty" -vl

    rm -f "$LOG"
    mkdir "$LOG"
    expect 0 "this run is not logged" -v
    expect 1 "logging is turned off" -vl
    rmdir "$LOG"

    printf 'no_log=true\n' > "$CONFIG"
    expect 1 "logging is turned off" -vl

    expect 1 "Expected <source>:<target>" -cp sda
    expect 1 "Expected <source>:<target>" -mnt :x
    expect 1 "Expected <iso>:<target>" -iso x.iso
else
    expect 1 "requires root" -vl
    expect 1 "requires root" -cl

    expect 1 "requires root" -ow "$NAME"
    expect 1 "requires root" -ow "$NAME" -qk -y
    expect 1 "requires root" -cp "$NAME:$NAME-2"
    expect 1 "requires root" -iso "$NAME.iso:$NAME"
    expect 1 "requires root" -mnt "$NAME:$WORK/mnt"
    expect 1 "requires root" -umnt "$WORK/not-mounted"
    expect 1 "requires root" -hl "$NAME"
    expect 1 "requires root" -pt "/dev/$NAME"
    expect 1 "requires root" -s "/dev/$NAME"
fi

env -u HOME "$BIN" -v > /dev/null 2>&1 && passed=$((passed + 1)) || { failed=$((failed + 1)); echo "    FAIL  runs without HOME"; }

rm -f "$CONFIG" "$LOG"
rmdir "$WORK/home/.config/sectrc" "$WORK/home/.config" "$WORK/home" "$WORK" 2>/dev/null

printf '  %-14s %4d checks   %s\n' "cli" "$((passed + failed))" "$([[ $failed -eq 0 ]] && echo ok || echo FAILED)"
[[ $failed -eq 0 ]]
