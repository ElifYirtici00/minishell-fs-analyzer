#!/usr/bin/env bash

set -uo pipefail

export LC_ALL=C
export PATH=/usr/bin:/bin

ROOT=$(cd "$(dirname "$0")/.." && pwd)

MODE="full"

case "${1:-}" in
    "")
        ;;
    --partial)
        MODE="partial"
        ;;
    *)
        echo "Usage: $0 [--partial]" >&2
        exit 2
        ;;
esac

if [[ "$#" -gt 1 ]]; then
    echo "Too many arguments" >&2
    exit 2
fi

TMP=$(mktemp -d /tmp/minishell_suite.XXXXXX) || exit 1

trap 'rm -rf -- "$TMP"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

BIN="$TMP/minishell"
DRIVER="$TMP/file_ops_driver"
LSEEK_TEST="$TMP/test_lseek"

PASS=0
FAIL=0
SKIP=0

shell_input() {
    printf '%s\n' "$@" |
        timeout 600 "$BIN" 3>&- 9>&-
}

file_command() {
    if [[ "$MODE" == "partial" ]]; then
        timeout 600 "$DRIVER" "$@"
    else
        shell_input "$*"
    fi
}

expect_file() {
    printf '%s' "$2" | cmp -s - "$1"
}

run_group() {
    local id="$1"
    local description="$2"
    local function_name="$3"

    mkdir -p "$TMP/$id" || exit 1

    echo
    echo "=== $id: $description ==="

    if (
        cd "$TMP/$id" || exit 1
        "$function_name"
    ) > "$TMP/$id.log" 2>&1; then

        cat "$TMP/$id.log"
        echo "PASS: $description"
        PASS=$((PASS + 1))
    else
        cat "$TMP/$id.log"
        echo "FAIL: $description"
        FAIL=$((FAIL + 1))
    fi
}

skip_group() {
    echo "SKIP: $1 - $2"
    SKIP=$((SKIP + 1))
}

source "$ROOT/tests/suite/shell_cases.sh" || exit 1
source "$ROOT/tests/suite/directory_cases.sh" || exit 1
source "$ROOT/tests/suite/file_cases.sh" || exit 1
source "$ROOT/tests/suite/benchmark_cases.sh" || exit 1

echo "=== Mini-Shell Unified Test Suite ==="
echo "Mode: $MODE"
echo "Git commit: $(git -C "$ROOT" rev-parse HEAD)"
echo "Temporary workspace: $TMP"

echo
echo "Building mini-shell..."

if ! gcc -Wall -Wextra -Wpedantic -Werror \
    -I"$ROOT/include" \
    "$ROOT"/src/*.c \
    -o "$BIN"; then

    echo "FAIL: Mini-shell compilation"
    exit 1
fi

echo "PASS: Warning-free compilation"

if ! gcc -Wall -Wextra -Wpedantic -Werror \
    "$ROOT/tests/test_lseek.c" -o "$LSEEK_TEST"; then
    echo "FAIL: lseek learning-outcome test compilation"
    exit 1
fi

REDIRECTION_READY=0
FILE_OPS_READY=0

if [[ -f "$ROOT/src/redirection.c" ]]; then
    REDIRECTION_READY=1
fi

if [[ "$MODE" == "partial" &&
      -f "$ROOT/src/file_ops.c" &&
      -f "$ROOT/tests/file_ops_driver.c" ]]; then

    if ! gcc -Wall -Wextra -Wpedantic -Werror \
        -I"$ROOT/include" \
        "$ROOT/src/file_ops.c" \
        "$ROOT/tests/file_ops_driver.c" \
        -o "$DRIVER"; then

        echo "FAIL: File operations compilation"
        exit 1
    fi

    FILE_OPS_READY=1
fi

run_group T01 \
    "External execution and child waiting" \
    test_external

if [[ "$MODE" == "full" ||
      "$REDIRECTION_READY" -eq 1 ]]; then

    run_group T02 \
        "Output overwrite and append" \
        test_overwrite_append

    run_group T03 \
        "Input redirection" \
        test_input

    run_group T04 \
        "Redirection ordering" \
        test_redirection_order

    run_group T05 \
        "Arbitrary file descriptors" \
        test_arbitrary_fd
else
    skip_group T02 "Redirection module pending"
    skip_group T03 "Redirection module pending"
    skip_group T04 "Redirection module pending"
    skip_group T05 "Redirection module pending"
fi

run_group T06 \
    "myls classification" \
    test_myls

run_group T07 \
    "mydu traversal and hard links" \
    test_mydu

if [[ "$MODE" == "full" ||
      "$FILE_OPS_READY" -eq 1 ]]; then

    run_group T08 \
        "Links, readlink, chmod and umask" \
        test_file_operations

    run_group T09 \
        "Open descriptor after unlink" \
        test_unlink

    run_group T10 \
        "I/O benchmark and copy verification" \
        test_benchmark
else
    skip_group T08 "File operations module pending"
    skip_group T09 "File operations module pending"
    skip_group T10 "Benchmark module pending"
fi

echo
echo "=== Final Results ==="
echo "Passed: $PASS"
echo "Failed: $FAIL"
echo "Skipped: $SKIP"

if [[ "$FAIL" -ne 0 ]]; then
    exit 1
fi

if [[ "$MODE" == "full" && "$PASS" -ne 10 ]]; then
    exit 1
fi

if [[ "$MODE" == "partial" ]]; then
    echo "Partial verification only."
    echo "Final integration testing is still required."
else
    echo "All mandatory scenario groups passed."
fi

exit 0