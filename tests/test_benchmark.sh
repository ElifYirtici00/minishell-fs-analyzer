#!/usr/bin/env bash
# test_benchmark.sh - Integration & regression tests for Section 4.6
#
# Usage:
#   ./tests/test_benchmark.sh [driver_binary]

set -euo pipefail

TMP_ROOT=${TMPDIR:-/tmp}
if ! TMPDIR_TEST=$(mktemp -d "$TMP_ROOT/minishell_bench_test.XXXXXX") ||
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

echo "=== I/O Buffering Benchmark Tests ==="

# --- B1: Argument & source file validation ---
SMALL_SRC="$TMPDIR_TEST/small.bin"
echo "too small" > "$SMALL_SRC"
TARGET_PRE="$TMPDIR_TEST/out_target"

assert_fail "B1.1 mycat_bench rejects missing target arg" "$DRIVER" mycat_bench "$SMALL_SRC"
assert_fail "B1.2 mycat_bench rejects extra args" "$DRIVER" mycat_bench "$SMALL_SRC" "$TARGET_PRE" extra
assert_fail "B1.3 mycat_bench rejects nonexistent source" "$DRIVER" mycat_bench "$TMPDIR_TEST/missing.bin" "$TARGET_PRE"
assert_fail "B1.4 mycat_bench rejects directory as source" "$DRIVER" mycat_bench "$TMPDIR_TEST" "$TARGET_PRE"
assert_fail "B1.5 mycat_bench rejects source < 20 MiB" "$DRIVER" mycat_bench "$SMALL_SRC" "$TARGET_PRE"

# --- B2: Source/destination collision prevention ---
COL_SRC="$TMPDIR_TEST/col_src.bin"
COL_HLINK="$TMPDIR_TEST/col_hlink.bin"
COL_SLINK="$TMPDIR_TEST/col_slink.bin"
"$DRIVER" --create-src "$COL_SRC" 4096
ln "$COL_SRC" "$COL_HLINK"
ln -s "$COL_SRC" "$COL_SLINK"

assert_fail "B2.1 bench_copy rejects identical src and dst path" \
    "$DRIVER" --bench-copy "$COL_SRC" "$COL_SRC" 1 1024
assert_fail "B2.2 bench_copy rejects hard-link alias collision" \
    "$DRIVER" --bench-copy "$COL_SRC" "$COL_HLINK" 1 1024
assert_fail "B2.3 bench_copy rejects symlink alias collision" \
    "$DRIVER" --bench-copy "$COL_SRC" "$COL_SLINK" 1 1024
assert_ok "B2.4 collision did not truncate source file" \
    test "$(stat -c %s "$COL_SRC")" -eq 4096

# --- B3: Verification mismatch regression ---
MISMATCH_SRC="$TMPDIR_TEST/mismatch_src.bin"
MISMATCH_DST="$TMPDIR_TEST/mismatch_dst.bin"
printf 'source-content' > "$MISMATCH_SRC"
printf 'different-data' > "$MISMATCH_DST"
if "$DRIVER" --verify "$MISMATCH_SRC" "$MISMATCH_DST" >/dev/null 2>&1; then
    echo "  FAIL: verifier detects byte-for-byte mismatch"
    FAIL=$((FAIL + 1))
else
    VERIFY_RC=$?
    if [ "$VERIFY_RC" -eq 2 ]; then
        echo "  PASS: verifier detects byte-for-byte mismatch"
        PASS=$((PASS + 1))
    else
        echo "  FAIL: verifier returned unexpected status $VERIFY_RC"
        FAIL=$((FAIL + 1))
    fi
fi

# --- B3: Full 20 MiB benchmark execution & verification ---
BENCH_SRC="$TMPDIR_TEST/bench_src_20m.bin"
BENCH_TGT="$TMPDIR_TEST/bench_out"
"$DRIVER" --create-src "$BENCH_SRC" $((20 * 1024 * 1024))

assert_fail "B4.1 mycat_bench rejects same source and target" \
    "$DRIVER" mycat_bench "$BENCH_SRC" "$BENCH_SRC"

OUTPUT=$("$DRIVER" mycat_bench "$BENCH_SRC" "$BENCH_TGT" 2>&1)
BENCH_RC=$?
assert_ok "B4.2 mycat_bench exits 0 on valid 20 MiB source" test "$BENCH_RC" -eq 0

assert_ok "B3.3 byte-SC method in output"  bash -c "echo \"\$1\" | grep -q 'byte-SC'"  _ "$OUTPUT"
assert_ok "B3.4 buf-SC method in output"   bash -c "echo \"\$1\" | grep -q 'buf-SC'"   _ "$OUTPUT"
assert_ok "B3.5 char-STD method in output" bash -c "echo \"\$1\" | grep -q 'char-STD'" _ "$OUTPUT"
assert_ok "B3.6 blk-STD method in output"  bash -c "echo \"\$1\" | grep -q 'blk-STD'"  _ "$OUTPUT"

assert_ok "B3.7 128 B buffer size in output"  bash -c "echo \"\$1\" | grep -q '128 B'"  _ "$OUTPUT"
assert_ok "B3.8 1 KiB buffer size in output"  bash -c "echo \"\$1\" | grep -q '1 KiB'"  _ "$OUTPUT"
assert_ok "B3.9 8 KiB buffer size in output"  bash -c "echo \"\$1\" | grep -q '8 KiB'"  _ "$OUTPUT"
assert_ok "B3.10 64 KiB buffer size in output" bash -c "echo \"\$1\" | grep -q '64 KiB'" _ "$OUTPUT"

assert_ok "B3.11 OK verification status in output" bash -c "echo \"\$1\" | grep -q 'OK'" _ "$OUTPUT"

SRC_SZ=$(stat -c %s "$BENCH_SRC")
assert_ok "B3.12 separate target file for byte-SC matches source size" \
    test "$(stat -c %s "${BENCH_TGT}_byte_sc")" -eq "$SRC_SZ"
assert_ok "B3.13 separate target file for blk-STD 64KiB matches source size" \
    test "$(stat -c %s "${BENCH_TGT}_blk_std_64KiB")" -eq "$SRC_SZ"

echo ""
echo "Results: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ] && exit 0 || exit 1
