#!/usr/bin/env bash
# test_file_ops.sh - Integration & regression tests for Section 4.5
#
# Usage:
#   ./tests/test_file_ops.sh [driver_binary]

set -euo pipefail

TMP_ROOT=${TMPDIR:-/tmp}
if ! TMPDIR_TEST=$(mktemp -d "$TMP_ROOT/minishell_fileops_test.XXXXXX") ||
   [ -z "$TMPDIR_TEST" ] || [ ! -d "$TMPDIR_TEST" ]; then
    echo 'FAIL: could not create an isolated temporary directory' >&2
    exit 1
fi
trap 'rm -rf -- "$TMPDIR_TEST"' EXIT

DRIVER="${1:-$TMPDIR_TEST/file_ops_driver}"
PASS=0
FAIL=0

if [ ! -x "$DRIVER" ]; then
    echo "Building test driver..."
    if ! gcc -Wall -Wextra -Wpedantic -Iinclude tests/file_ops_driver.c src/file_ops.c -o "$DRIVER"; then
        echo "FAIL: Could not compile file_ops_driver"
        exit 1
    fi
fi

LSEEK_TEST="$TMPDIR_TEST/test_lseek"
if ! gcc -Wall -Wextra -Wpedantic -Werror tests/test_lseek.c -o "$LSEEK_TEST"; then
    echo "FAIL: Could not compile lseek test"
    exit 1
fi

assert_ok() {
    local desc="$1"
    shift
    if "$@" > /dev/null 2>&1; then
        echo "  PASS: $desc"
        PASS=$((PASS + 1))
    else
        echo "  FAIL: $desc"
        FAIL=$((FAIL + 1))
    fi
}

assert_fail() {
    local desc="$1"
    shift
    if "$@" > /dev/null 2>&1; then
        echo "  FAIL: $desc (expected failure, got success)"
        FAIL=$((FAIL + 1))
    else
        echo "  PASS: $desc"
        PASS=$((PASS + 1))
    fi
}

echo "=== File & Link Operations Tests ==="

# --- T1: mylink (hard link) ---
SRC="$TMPDIR_TEST/original.txt"
HLINK="$TMPDIR_TEST/hardlink.txt"
echo "hello" > "$SRC"
assert_ok "T1.1 mylink creates hard link" "$DRIVER" mylink "$SRC" "$HLINK"
assert_ok "T1.2 mylink preserves inode" test "$(stat -c %i "$SRC")" = "$(stat -c %i "$HLINK")"
assert_fail "T1.3 mylink rejects missing args" "$DRIVER" mylink "$SRC"

# --- T2: mysymlink (symbolic link) ---
SLINK="$TMPDIR_TEST/symlink.txt"
assert_ok "T2.1 mysymlink creates symlink" "$DRIVER" mysymlink "$SRC" "$SLINK"
assert_ok "T2.2 symlink exists as link" test -L "$SLINK"

# --- T3: myreadlink (fixed parsing + error handling) ---
READLINK_OUT=$("$DRIVER" myreadlink "$SLINK" 2>/dev/null)
EXPECTED_LINE="$SLINK -> $SRC"
assert_ok "T3.1 myreadlink outputs expected target" test "$READLINK_OUT" = "$EXPECTED_LINE"
assert_fail "T3.2 myreadlink rejects regular file" "$DRIVER" myreadlink "$SRC"
assert_fail "T3.3 myreadlink rejects nonexistent path" "$DRIVER" myreadlink "$TMPDIR_TEST/no_such_link"

# --- T4: mychmod (valid + invalid octal regression tests) ---
CFILE="$TMPDIR_TEST/chmodtest.txt"
echo "data" > "$CFILE"
assert_ok "T4.1 mychmod sets 0600" "$DRIVER" mychmod 0600 "$CFILE"
assert_ok "T4.2 stat confirms 600" test "$(stat -c %a "$CFILE")" = "600"
assert_ok "T4.3 mychmod sets 0755" "$DRIVER" mychmod 0755 "$CFILE"
assert_ok "T4.4 stat confirms 755" test "$(stat -c %a "$CFILE")" = "755"
assert_fail "T4.5 mychmod rejects non-octal digits (089)" "$DRIVER" mychmod 089 "$CFILE"
assert_fail "T4.6 mychmod rejects trailing garbage (755x)" "$DRIVER" mychmod 755x "$CFILE"
assert_fail "T4.7 mychmod rejects negative mode (-0644)" "$DRIVER" mychmod -0644 "$CFILE"
assert_fail "T4.8 mychmod rejects out-of-range mode (10000)" "$DRIVER" mychmod 10000 "$CFILE"
assert_fail "T4.9 mychmod rejects empty mode" "$DRIVER" mychmod "" "$CFILE"
assert_fail "T4.10 mychmod rejects extra args" "$DRIVER" mychmod 0644 "$CFILE" extra

# --- T5: myumask (mandatory mask syntax + parent-process persistence + validation) ---
assert_fail "T5.1 myumask rejects missing mask" "$DRIVER" myumask
assert_fail "T5.2 myumask rejects extra args" "$DRIVER" myumask 0022 extra
assert_fail "T5.3 myumask rejects non-octal mask (089)" "$DRIVER" myumask 089
assert_fail "T5.4 myumask rejects out-of-range mask (1000)" "$DRIVER" myumask 1000
assert_fail "T5.5 myumask rejects negative mask (-022)" "$DRIVER" myumask -022

UMASK_SESSION_OUT=$(printf "myumask 0077\nmyumask 0022\nexit\n" | "$DRIVER" 2>/dev/null)
assert_ok "T5.6 myumask persists in parent process across commands" \
    bash -c "echo \"\$1\" | grep -q 'umask changed from 0077 to 0022'" _ "$UMASK_SESSION_OUT"

# --- T6: myunlink (fd access after unlink + error handling) ---
UFILE="$TMPDIR_TEST/unlink_test.txt"
echo "content" > "$UFILE"
UNLINK_OUT=$("$DRIVER" myunlink "$UFILE" 2>&1)
UNLINK_RC=$?
assert_ok "T6.1 myunlink exits 0" test "$UNLINK_RC" -eq 0
assert_ok "T6.2 myunlink removes directory entry" test ! -e "$UFILE"
assert_ok "T6.3 myunlink confirms continued fd access" \
    bash -c "echo \"\$1\" | grep -qi 'inode still alive'" _ "$UNLINK_OUT"
assert_ok "T6.4 final-link removal reports inode eligible for reclamation" \
    bash -c "echo \"\$1\" | grep -q 'inode is eligible for reclamation'" _ "$UNLINK_OUT"

HARDLINK_SRC="$TMPDIR_TEST/hardlink_source.txt"
HARDLINK_ALIAS="$TMPDIR_TEST/hardlink_alias.txt"
printf 'linked-data' > "$HARDLINK_SRC"
ln "$HARDLINK_SRC" "$HARDLINK_ALIAS"
HARDLINK_OUT=$("$DRIVER" myunlink "$HARDLINK_ALIAS" 2>&1)
assert_ok "T6.5 unlinking one hard link preserves the inode" test -f "$HARDLINK_SRC"
assert_ok "T6.6 remaining hard link is reported" \
    bash -c "echo \"\$1\" | grep -q 'inode remains linked (1 link remains)'" _ "$HARDLINK_OUT"

assert_ok "T6.7 lseek repositions an open descriptor after unlink" "$LSEEK_TEST"
assert_fail "T6.8 myunlink fails on nonexistent file" "$DRIVER" myunlink "$TMPDIR_TEST/no_such_file"

# --- T7: Unknown command ---
assert_fail "T7.1 driver rejects unknown command" "$DRIVER" unknown_cmd

echo ""
echo "Results: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ] && exit 0 || exit 1
