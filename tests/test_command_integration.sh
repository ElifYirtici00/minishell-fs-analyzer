#!/usr/bin/env bash

set -euo pipefail

cd "$(dirname "$0")/.."

BIN=${1:-./minishell}
if [ ! -x "$BIN" ]; then
    echo "FAIL: compiled minishell not found: $BIN" >&2
    exit 1
fi

if ! TMP_DIR=$(mktemp -d) || [ -z "$TMP_DIR" ] || [ ! -d "$TMP_DIR" ]; then
    echo 'FAIL: could not create an isolated temporary directory' >&2
    exit 1
fi
trap 'rm -rf -- "$TMP_DIR"' EXIT

PASS=0
FAIL=0

pass() {
    echo "PASS: $1"
    PASS=$((PASS + 1))
}

fail() {
    echo "FAIL: $1" >&2
    FAIL=$((FAIL + 1))
}

assert_contains() {
    local description=$1
    local output=$2
    local expected=$3

    if grep -Fq "$expected" <<<"$output"; then
        pass "$description"
    else
        fail "$description: expected '$expected'"
    fi
}

assert_file() {
    local description=$1
    local path=$2

    if [ -e "$path" ]; then
        pass "$description"
    else
        fail "$description: missing '$path'"
    fi
}

assert_status() {
    local description=$1
    local expected=$2
    shift 2
    local actual

    set +e
    "$@" >/dev/null 2>&1
    actual=$?
    set -e
    if [ "$actual" -eq "$expected" ]; then
        pass "$description"
    else
        fail "$description: expected $expected, got $actual"
    fi
}

assert_equals() {
    local description=$1
    local expected=$2
    local actual=$3

    if [ "$actual" = "$expected" ]; then
        pass "$description"
    else
        fail "$description: expected '$expected', got '$actual'"
    fi
}

DATA="$TMP_DIR/data"
mkdir -p "$DATA/subdir"
printf 'source\n' > "$DATA/source.txt"
printf 'child\n' > "$DATA/child.txt"
chmod 0644 "$DATA/source.txt"
ln -s source.txt "$DATA/source-link"

DU_DATA="$TMP_DIR/du-data"
mkdir -p "$DU_DATA/subdir"
truncate -s 1000 "$DU_DATA/a.bin"
truncate -s 2000 "$DU_DATA/subdir/b.bin"
ln "$DU_DATA/a.bin" "$DU_DATA/subdir/a-hard-link.bin"

output=$(printf '%s\n' "myls -F $DATA" exit | "$BIN")
assert_contains 'myls classifies regular files' "$output" 'source.txt'
assert_contains 'myls classifies directories' "$output" 'subdir/'
assert_contains 'myls classifies symbolic links' "$output" 'source-link@'

output=$(printf '%s\n' "mydu $DU_DATA" exit | "$BIN")
du_total=$(awk '/^Total:/{print $2}' <<<"$output")
assert_equals 'mydu deduplicates hard links by default' 3000 "$du_total"
output=$(printf '%s\n' "mydu -n $DU_DATA" exit | "$BIN")
du_no_dedup_total=$(awk '/^Total:/{print $2}' <<<"$output")
assert_equals 'mydu -n counts hard links separately' 4000 "$du_no_dedup_total"

myls_redirect="$DATA/myls-output"
myls_stdout="$TMP_DIR/myls-stdout"
printf '%s\n' "myls -F $DATA > $myls_redirect" \
    'printf after-myls' exit | "$BIN" >"$myls_stdout"
assert_contains 'child project output is redirected' \
    "$(cat "$myls_redirect")" 'source-link@'
assert_equals 'redirected child output is absent from original stdout' \
    after-myls "$(cat "$myls_stdout")"
pass 'subsequent command writes to restored stdout after child redirection'

printf '%s\n' "mylink $DATA/source.txt $DATA/hard-link" \
    exit | "$BIN" >/dev/null
assert_file 'mylink creates a hard link' "$DATA/hard-link"
if [ "$(stat -c %i "$DATA/source.txt")" = "$(stat -c %i "$DATA/hard-link")" ]; then
    pass 'mylink preserves the source inode'
else
    fail 'mylink did not preserve the source inode'
fi

printf '%s\n' "mysymlink $DATA/source.txt $DATA/new-link" \
    exit | "$BIN" >/dev/null
if [ -L "$DATA/new-link" ]; then
    pass 'mysymlink creates a symbolic link'
else
    fail 'mysymlink did not create a symbolic link'
fi
output=$(printf '%s\n' "myreadlink $DATA/new-link" exit | "$BIN")
assert_contains 'myreadlink reports the symbolic-link target' "$output" \
    "$DATA/new-link -> $DATA/source.txt"

printf '%s\n' "mychmod 0600 $DATA/source.txt" exit | "$BIN" >/dev/null
if [ "$(stat -c %a "$DATA/source.txt")" = 600 ]; then
    pass 'mychmod changes permissions'
else
    fail 'mychmod did not change permissions'
fi

umask_file="$DATA/umask-created"
umask_output=$(printf '%s\n' \
    'myumask 0077' \
    "touch $umask_file" \
    'exit' | "$BIN")
assert_contains 'myumask executes in the parent shell' "$umask_output" \
    'umask changed from'
if [ "$(stat -c %a "$umask_file")" = 600 ]; then
    pass 'myumask persists for a later child command'
else
    fail 'myumask did not persist for a later child command'
fi

invalid_umask_status=0
set +e
printf '%s\n' 'myumask 089' | "$BIN" >/dev/null 2>"$TMP_DIR/invalid-umask-status.err"
invalid_umask_status=$?
set -e
assert_equals 'invalid myumask returns nonzero status' 1 "$invalid_umask_status"

invalid_state_file="$DATA/invalid-umask-created"
invalid_state_output=$(printf '%s\n' \
    'myumask 0077' \
    'myumask 089' \
    "touch $invalid_state_file" \
    'printf continued-after-invalid-umask' exit |
    "$BIN" 2>"$TMP_DIR/invalid-umask-state.err")
assert_contains 'invalid myumask reports its validation error' \
    "$(cat "$TMP_DIR/invalid-umask-state.err")" 'Invalid octal mode'
assert_contains 'shell continues after invalid myumask' \
    "$invalid_state_output" 'continued-after-invalid-umask'
assert_equals 'invalid myumask preserves the prior umask' 600 \
    "$(stat -c %a "$invalid_state_file")"

failed_umask_file="$DATA/failed-umask-created"
failed_umask_output=$(printf '%s\n' \
    'myumask 0022' \
    "myumask 0077 < $DATA/missing-input" \
    "touch $failed_umask_file" \
    'exit' | "$BIN" 2>"$TMP_DIR/failed-umask.err")
assert_contains 'failed parent redirection reports an error' \
    "$(cat "$TMP_DIR/failed-umask.err")" 'minishell:'
if [ "$(stat -c %a "$failed_umask_file")" = 644 ]; then
    pass 'failed parent redirection prevents umask changes'
else
    fail 'failed parent redirection changed umask state'
fi

unlink_target="$DATA/remove-me"
printf x > "$unlink_target"
printf '%s\n' "myunlink $unlink_target" exit | "$BIN" >/dev/null
if [ ! -e "$unlink_target" ]; then
    pass 'myunlink removes a file'
else
    fail 'myunlink left the file in place'
fi

child_file_redirect="$DATA/mylink-output"
printf '%s\n' "mylink $DATA/source.txt $DATA/redirected-hard-link > $child_file_redirect" \
    exit | "$BIN" >/dev/null
assert_contains 'file-operation project output is redirected' \
    "$(cat "$child_file_redirect")" 'Hard link'
assert_file 'redirected file-operation command still performs its operation' \
    "$DATA/redirected-hard-link"

parent_redirect="$DATA/parent-redirect"
parent_stdout="$TMP_DIR/parent-stdout"
printf '%s\n' "myumask 0022 > $parent_redirect" \
    'printf restored' exit | "$BIN" >"$parent_stdout"
assert_contains 'parent descriptor restoration returns stdout' \
    "$(cat "$parent_stdout")" 'restored'
assert_contains 'parent command output reaches its redirection' \
    "$(cat "$parent_redirect")" 'umask changed'

failure_redirect="$DATA/parent-failure-output"
failure_stdout="$TMP_DIR/parent-failure-stdout"
failure_stderr="$TMP_DIR/parent-failure-stderr"
failure_state_file="$DATA/parent-failure-created"
printf '%s\n' \
    'myumask 0077' \
    "myumask 089 > $failure_redirect 2>&1" \
    "touch $failure_state_file" \
    'printf after-parent-failure' \
    "sh -c 'printf after-parent-failure-stderr >&2'" exit |
    "$BIN" >"$failure_stdout" 2>"$failure_stderr"
assert_contains 'invalid parent command diagnostics are redirected' \
    "$(cat "$failure_redirect")" 'Invalid octal mode'
assert_contains 'parent stdout is restored after command failure' \
    "$(cat "$failure_stdout")" 'after-parent-failure'
assert_equals 'parent stderr is restored after command failure' \
    after-parent-failure-stderr "$(cat "$failure_stderr")"
assert_equals 'failed parent command preserves the previous umask' 600 \
    "$(stat -c %a "$failure_state_file")"

both="$DATA/both"
printf '%s\n' "sh -c 'printf out; printf err >&2' > $both 2>&1" \
    exit | "$BIN" >/dev/null
if [ "$(cat "$both")" = outerr ]; then
    pass 'stdout then stderr duplication preserves redirection order'
else
    fail 'stdout then stderr duplication produced unexpected output'
fi

reverse_stdout="$TMP_DIR/reverse-stdout"
reverse_file="$DATA/reverse"
printf '%s\n' "sh -c 'printf out; printf err >&2' 2>&1 > $reverse_file" \
    exit | "$BIN" >"$reverse_stdout"
if [ "$(cat "$reverse_file")" = out ] &&
   [ "$(cat "$reverse_stdout")" = err ]; then
    pass 'stderr duplication then stdout redirection preserves order'
else
    fail 'reverse redirection order was not preserved'
fi

fd3="$DATA/fd3"
fd9="$DATA/fd9"
printf '%s\n' "sh -c 'printf three >&3' 3> $fd3" exit |
    "$BIN" >/dev/null
printf '%s\n' "sh -c 'printf nine >&9' 9> $fd9" exit |
    "$BIN" >/dev/null
if [ "$(cat "$fd3")" = three ] && [ "$(cat "$fd9")" = nine ]; then
    pass 'arbitrary descriptors 3 and 9 are supported'
else
    fail 'arbitrary descriptor redirection failed'
fi

project_fd3="$DATA/project-fd3"
project_fd9="$DATA/project-fd9"
project_fd_stdout="$TMP_DIR/project-fd-stdout"
printf '%s\n' "myls -F $DATA 3> $project_fd3 > /dev/fd/3 2>&1" \
    'printf after-project-fd3' exit | "$BIN" >"$project_fd_stdout"
printf '%s\n' "myreadlink $DATA/new-link 9> $project_fd9 > /dev/fd/9 2>&1" \
    'printf after-project-fd9' exit | "$BIN" >>"$project_fd_stdout"
assert_contains 'project output can be routed through descriptor 3' \
    "$(cat "$project_fd3")" 'source-link@'
assert_contains 'project output can be routed through descriptor 9' \
    "$(cat "$project_fd9")" 'new-link ->'
assert_equals 'project descriptor redirections restore stdout' \
    after-project-fd3after-project-fd9 "$(cat "$project_fd_stdout")"

invalid_output=$(printf '%s\n' \
    "mychmod 089 $DATA/source.txt" \
    'printf continued' exit | "$BIN" 2>"$TMP_DIR/invalid.err")
assert_contains 'invalid project arguments report an error' \
    "$(cat "$TMP_DIR/invalid.err")" 'Invalid octal mode'
assert_contains 'shell continues after project-command failure' \
    "$invalid_output" 'continued'

assert_status 'nonzero project-command status propagates' 1 \
    bash -c "printf '%s\\n' 'mychmod 089 $DATA/source.txt' | '$BIN'"
assert_status 'external command execution remains available' 7 \
    bash -c "printf '%s\\n' \"sh -c 'exit 7'\" | '$BIN'"

benchmark_source="$DATA/benchmark-source"
benchmark_prefix="$DATA/benchmark-output"
dd if=/dev/zero of="$benchmark_source" bs=1M count=20 status=none
benchmark_output=$(printf '%s\n' \
    "mycat_bench $benchmark_source $benchmark_prefix" exit |
    "$BIN")
assert_contains 'mycat_bench runs through the shell' "$benchmark_output" 'byte-SC'
benchmark_target="${benchmark_prefix}_blk_std_64KiB"
if [ "$(stat -c %s "$benchmark_target")" -eq 20971520 ] &&
   cmp -s "$benchmark_source" "$benchmark_target"; then
    pass 'mycat_bench output size and content are correct'
else
    fail 'mycat_bench output verification failed'
fi

echo "Results: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
