#!/bin/bash

set -eu

cd "$(dirname "$0")/.."

export LC_ALL=C

TMP_DIR=$(mktemp -d)
BIN="$TMP_DIR/mydu"
DATA="$TMP_DIR/tree"

trap 'chmod -R u+rwx "$TMP_DIR"; rm -rf -- "$TMP_DIR"' EXIT

fail() {
    echo "FAIL: $1"
    exit 1
}

check_total() {
    local expected=$1
    shift

    local output
    output=$("$BIN" "$@") || fail "Command execution: $*"

    [[ "$output" == "Total: $expected bytes ("* ]] ||
        fail "Expected $expected bytes: $output"
}

gcc -Wall -Wextra -Wpedantic -Werror -Iinclude \
    src/dir_manager.c tests/mydu_main.c -o "$BIN"

echo "PASS: Standalone compilation"

mkdir -p "$DATA/sub" "$DATA/empty"

truncate -s 1000 "$DATA/a.txt"
truncate -s 2000 "$DATA/sub/b.txt"

check_total 3000 "$DATA"
check_total 3000 -n "$DATA"

echo "PASS: Nested directories without hard links"

ln "$DATA/a.txt" "$DATA/sub/a_hardlink.txt"

ln -s a.txt "$DATA/link"
ln -s .. "$DATA/sub/loop"
ln -s missing "$DATA/broken_link"

mkfifo "$DATA/pipe"

check_total 3000 "$DATA"
check_total 4000 -n "$DATA"

echo "PASS: Hard link tracking and -n mode"

OUTPUT=$("$BIN" "$DATA")

grep -Fxq 'Total: 3000 bytes (2.93 KiB)' <<< "$OUTPUT" ||
    fail "KiB output"

grep -Fxq 'Files: 3' <<< "$OUTPUT" ||
    fail "File count"

grep -Fxq 'Directories: 3' <<< "$OUTPUT" ||
    fail "Directory count"

grep -Fxq 'Errors: 0' <<< "$OUTPUT" ||
    fail "Unexpected traversal errors"

echo "PASS: Counters and KiB output"

OUTPUT=$(cd "$DATA" && "$BIN")

[[ "$OUTPUT" == 'Total: 3000 bytes ('* ]] ||
    fail "Default directory"

echo "PASS: Default directory"

check_total 0 "$DATA/empty"

echo "PASS: Empty directory"

truncate -s 24 "$DATA/.hidden"

check_total 3024 "$DATA"

echo "PASS: Hidden files"

mkdir "$TMP_DIR/large"
truncate -s 2097152 "$TMP_DIR/large/file"

OUTPUT=$("$BIN" "$TMP_DIR/large")

grep -Fxq 'Total: 2097152 bytes (2.00 MiB)' <<< "$OUTPUT" ||
    fail "MiB output"

echo "PASS: MiB output"

for path in "$DATA/missing" "$DATA/a.txt" "$DATA/link"; do
    if "$BIN" "$path" > /dev/null 2>"$TMP_DIR/error"; then
        fail "Invalid directory: $path"
    fi

    [ -s "$TMP_DIR/error" ] ||
        fail "Missing error message"
done

if "$BIN" -x >/dev/null 2>&1; then
    fail "Invalid arguments"
fi

echo "PASS: Invalid paths and arguments"

mkdir "$TMP_DIR/deep"

CURRENT="$TMP_DIR/deep"

for i in $(seq 1 40); do
    CURRENT="$CURRENT/sub"
    mkdir "$CURRENT"
done

truncate -s 512 "$CURRENT/file"

OUTPUT=$( (ulimit -n 16; "$BIN" -n "$TMP_DIR/deep") ) ||
    fail "Deep directory traversal"

grep -Fxq 'Total: 512 bytes (0.50 KiB)' <<< "$OUTPUT" ||
    fail "Deep tree total"

grep -Fxq 'Directories: 41' <<< "$OUTPUT" ||
    fail "Deep tree directory count"

echo "PASS: Deep tree with limited file descriptors"

mkdir "$DATA/denied"

truncate -s 500 "$DATA/denied/file"
chmod 000 "$DATA/denied"

if [ "$(id -u)" -ne 0 ]; then
    if "$BIN" "$DATA" >"$TMP_DIR/partial" 2>"$TMP_DIR/error"; then
        fail "Permission error status"
    fi

    grep -Fxq 'Total: 3024 bytes (2.95 KiB)' "$TMP_DIR/partial" ||
        fail "Traversal did not continue"

    grep -Fxq 'Errors: 1' "$TMP_DIR/partial" ||
        fail "Error count"

    grep -Fxq 'Result: incomplete' "$TMP_DIR/partial" ||
        fail "Partial result"

    [ -s "$TMP_DIR/error" ] ||
        fail "Missing permission error"

    echo "PASS: Recoverable permission error"
else
    echo "SKIP: Permission test running as root"
fi

chmod 700 "$DATA/denied"

if command -v valgrind >/dev/null 2>&1; then
    valgrind --quiet --leak-check=full \
        --errors-for-leak-kinds=all --error-exitcode=99 \
        "$BIN" "$DATA" >/dev/null

    valgrind --quiet --leak-check=full \
        --errors-for-leak-kinds=all --error-exitcode=99 \
        "$BIN" -n "$DATA" >/dev/null

    echo "PASS: Memory cleanup"
else
    echo "SKIP: Valgrind is not installed"
fi

echo "All executed mydu functional tests passed."