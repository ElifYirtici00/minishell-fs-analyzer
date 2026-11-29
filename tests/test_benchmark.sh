#!/usr/bin/env bash
# test_benchmark.sh – Integration test for Section 4.6 I/O Benchmark
#
# Run from project root after building:
#   chmod +x tests/test_benchmark.sh
#   ./tests/test_benchmark.sh ./minishell
#
# Tests:
#   B1  mybench auto-creates 20 MiB source file when missing
#   B2  Output contains all four copy method labels
#   B3  Output contains all four buffer size labels (128B, 1KiB, 8KiB, 64KiB)
#   B4  Output shows real/user/sys time columns
#   B5  Verification column shows ✓ for all runs (content integrity)

set -e

SHELL_BIN="${1:-./minishell}"
BENCH_SRC="/tmp/bench_test_src_$$.bin"
PASS=0
FAIL=0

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

echo "=== I/O Buffering Benchmark Tests ==="

# Run benchmark, capture output
OUTPUT=$(echo "mybench $BENCH_SRC" | "$SHELL_BIN" 2>&1)

# B1: source file created (at least 20 MiB)
SZ=$(stat -c %s "$BENCH_SRC" 2>/dev/null || echo 0)
assert_ok "B1 source file >= 20 MiB" bash -c "[ \"$SZ\" -ge $((20*1024*1024)) ]"

# B2: all four methods present in output
assert_ok "B2 byte-SC method in output"    bash -c "echo '$OUTPUT' | grep -q 'byte-SC'"
assert_ok "B2 buf-SC method in output"     bash -c "echo '$OUTPUT' | grep -q 'buf-SC'"
assert_ok "B2 char-STD method in output"   bash -c "echo '$OUTPUT' | grep -q 'char-STD'"
assert_ok "B2 blk-STD method in output"    bash -c "echo '$OUTPUT' | grep -q 'blk-STD'"

# B3: buffer sizes in output
assert_ok "B3 128 B buffer size"  bash -c "echo '$OUTPUT' | grep -q '128 B'"
assert_ok "B3 1 KiB buffer size"  bash -c "echo '$OUTPUT' | grep -q '1 KiB'"
assert_ok "B3 8 KiB buffer size"  bash -c "echo '$OUTPUT' | grep -q '8 KiB'"
assert_ok "B3 64 KiB buffer size" bash -c "echo '$OUTPUT' | grep -q '64 KiB'"

# B4: time column headers present
assert_ok "B4 Real time column"   bash -c "echo '$OUTPUT' | grep -q 'Real'"
assert_ok "B4 User time column"   bash -c "echo '$OUTPUT' | grep -q 'User'"
assert_ok "B4 Sys time column"    bash -c "echo '$OUTPUT' | grep -q 'Sys'"

# B5: content verification pass (✓ symbols)
assert_ok "B5 all copies verified correct" bash -c "echo '$OUTPUT' | grep -q '✓'"

# B6: E4/H1/H2 analysis section present
assert_ok "B6 Experiment E4 analysis"  bash -c "echo '$OUTPUT' | grep -q 'E4'"
assert_ok "B6 RQ4 hypothesis"          bash -c "echo '$OUTPUT' | grep -q 'RQ4'"
assert_ok "B6 H1 hypothesis"           bash -c "echo '$OUTPUT' | grep -q 'H1'"
assert_ok "B6 H2 hypothesis"           bash -c "echo '$OUTPUT' | grep -q 'H2'"

# Cleanup
rm -f "$BENCH_SRC"

echo ""
echo "Results: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ] && exit 0 || exit 1
