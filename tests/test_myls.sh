#!/bin/bash

set -eu

cd "$(dirname "$0")/.."

TMP_DIR=$(mktemp -d)
BIN="$TMP_DIR/myls"
DATA="$TMP_DIR/data"

trap 'chmod -R u+rwx "$TMP_DIR"; rm -rf -- "$TMP_DIR"' EXIT

fail() {
    echo "FAIL: $1"
    exit 1
}

gcc -Wall -Wextra -Wpedantic -Werror -Iinclude \
    src/dir_manager.c tests/myls_main.c -o "$BIN"

echo "PASS: Standalone compilation"

mkdir -p "$DATA/folder"
touch "$DATA/normal.txt"
touch "$DATA/script.sh"
touch "$DATA/.hidden"

chmod 644 "$DATA/normal.txt"
chmod 755 "$DATA/script.sh"

ln -s folder "$DATA/link"
ln -s missing "$DATA/broken_link"

mkfifo "$DATA/mypipe"
chmod 755 "$DATA/mypipe"

EXPECTED=$(printf '%s\n' \
    'broken_link@' \
    'folder/' \
    'link@' \
    'mypipe' \
    'normal.txt' \
    'script.sh*')

ACTUAL=$("$BIN" -F "$DATA")

[ "$ACTUAL" = "$EXPECTED" ] || fail "File classification"

echo "PASS: File classification and ordering"

ACTUAL=$(cd "$DATA" && "$BIN" -F)

[ "$ACTUAL" = "$EXPECTED" ] || fail "Default directory"

echo "PASS: Default directory"

mkdir "$TMP_DIR/empty"

[ -z "$("$BIN" -F "$TMP_DIR/empty")" ] || fail "Empty directory"

echo "PASS: Empty directory"

if "$BIN" -F "$DATA/nonexistent" 2>"$TMP_DIR/error"; then
    fail "Invalid directory"
fi

[ -s "$TMP_DIR/error" ] || fail "Missing error message"

echo "PASS: Invalid directory"

if "$BIN" -F "$DATA/normal.txt" 2>/dev/null; then
    fail "Regular file as directory"
fi

echo "PASS: Regular file as directory"

if "$BIN" -X 2>/dev/null; then
    fail "Invalid arguments"
fi

echo "PASS: Invalid arguments"

mkdir "$TMP_DIR/denied"
chmod 000 "$TMP_DIR/denied"

if [ "$(id -u)" -ne 0 ]; then
    if "$BIN" -F "$TMP_DIR/denied" 2>/dev/null; then
        fail "Inaccessible directory"
    fi

    echo "PASS: Inaccessible directory"
else
    echo "SKIP: Permission test running as root"
fi

mkdir "$TMP_DIR/many"

for i in $(seq -w 1 100); do
    touch "$TMP_DIR/many/file_$i"
done

EXPECTED=$(ls -1 "$TMP_DIR/many" | LC_ALL=C sort)
ACTUAL=$("$BIN" -F "$TMP_DIR/many")

[ "$ACTUAL" = "$EXPECTED" ] || fail "Dynamic entry storage"

echo "PASS: Dynamic entry storage"

if command -v valgrind >/dev/null 2>&1; then
    valgrind --quiet --leak-check=full \
        --errors-for-leak-kinds=all --error-exitcode=99 \
        "$BIN" -F "$DATA" >/dev/null

    echo "PASS: Memory cleanup"
else
    echo "SKIP: Valgrind is not installed"
fi

echo "All mandatory myls functional tests passed."