#!/usr/bin/env bash
# test_file_ops.sh – Integration tests for Section 4.5 file/link operations
#
# Run from the project root after building:
#   chmod +x tests/test_file_ops.sh
#   ./tests/test_file_ops.sh ./minishell
#
# Tests:
#   T1  mylink    – hard link creation
#   T2  mysymlink – symbolic link creation
#   T3  myreadlink – symlink target read
#   T4  mychmod   – permission change
#   T5  myumask   – get/set umask
#   T6  myunlink  – unlink + continued fd access demo

set -e

SHELL_BIN="${1:-./minishell}"
TMPDIR_TEST=$(mktemp -d /tmp/minishell_test.XXXXXX)
PASS=0
FAIL=0

run_cmd() {
    # feed one command to minishell via stdin
    echo "$*" | "$SHELL_BIN"
}

assert_ok() {
    local desc="$1"; shift
    if "$@" > /dev/null 2>&1; then
        echo "  PASS: $desc"
        PASS=$((PASS+1))
    else
        echo "  FAIL: $desc"
        FAIL=$((FAIL+1))
    fi
}

echo "=== File & Link Operations Tests ==="

# --- T1: mylink (hard link) ---
SRC="$TMPDIR_TEST/original.txt"
HLINK="$TMPDIR_TEST/hardlink.txt"
echo "hello" > "$SRC"
run_cmd mylink "$SRC" "$HLINK" > /dev/null 2>&1 || true
assert_ok "T1 mylink creates hard link" test -f "$HLINK"
assert_ok "T1 mylink same inode" \
    bash -c "[ \"$(stat -c %i "$SRC")\" = \"$(stat -c %i "$HLINK")\" ]"

# --- T2: mysymlink (symbolic link) ---
SLINK="$TMPDIR_TEST/symlink.txt"
run_cmd mysymlink "$SRC" "$SLINK" > /dev/null 2>&1 || true
assert_ok "T2 mysymlink creates symlink" test -L "$SLINK"

# --- T3: myreadlink ---
TARGET=$(run_cmd myreadlink "$SLINK" 2>/dev/null | awk '{print $NF}')
assert_ok "T3 myreadlink returns target" \
    bash -c "[ \"$TARGET\" = \"$SRC\" ]"

# --- T4: mychmod ---
CFILE="$TMPDIR_TEST/chmodtest.txt"
echo "data" > "$CFILE"
run_cmd mychmod 0600 "$CFILE" > /dev/null 2>&1 || true
PERMS=$(stat -c %a "$CFILE")
assert_ok "T4 mychmod sets 600" bash -c "[ \"$PERMS\" = '600' ]"

# --- T5: myumask ---
OUT=$(run_cmd myumask 2>/dev/null)
assert_ok "T5 myumask prints current mask" bash -c "echo '$OUT' | grep -qE '[0-9]'"

# --- T6: myunlink (fd access after unlink demo) ---
UFILE="$TMPDIR_TEST/unlink_test.txt"
echo "content" > "$UFILE"
OUT=$(run_cmd myunlink "$UFILE" 2>&1)
assert_ok "T6 myunlink removes directory entry" test ! -e "$UFILE"
assert_ok "T6 myunlink shows continued fd access" bash -c "echo '$OUT' | grep -qi 'fd'"

# --- Cleanup ---
rm -rf "$TMPDIR_TEST"

echo ""
echo "Results: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ] && exit 0 || exit 1
