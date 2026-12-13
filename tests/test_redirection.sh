#!/usr/bin/env bash

set -euo pipefail

cd "$(dirname "$0")/.."

TMP_DIR=$(mktemp -d)
BIN="$TMP_DIR/minishell"
DRIVER="$TMP_DIR/redirection-driver"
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

assert_file_exact() {
    local description=$1
    local path=$2
    local expected=$3
    local actual

    actual=$(cat "$path")
    if [ "$actual" = "$expected" ]; then
        pass "$description"
    else
        fail "$description: expected '$expected', got '$actual'"
    fi
}

assert_contains() {
    local description=$1
    local output=$2
    local expected=$3

    if grep -Fq "$expected" <<< "$output"; then
        pass "$description"
    else
        fail "$description: expected '$expected', got '$output'"
    fi
}

gcc -Wall -Wextra -Wpedantic -Werror -Iinclude \
    src/shell.c src/redirection.c src/dir_manager.c src/file_ops.c \
    src/main.c -o "$BIN"
gcc -Wall -Wextra -Wpedantic -Werror -Iinclude \
    src/redirection.c tests/redirection_driver.c -o "$DRIVER"
pass 'warning-free redirection compilation'

overwrite="$TMP_DIR/overwrite"
printf 'old-content\n' > "$overwrite"
printf '%s\n' "printf new-content > $overwrite" 'exit' | "$BIN"
assert_file_exact 'output overwrite truncates existing file' "$overwrite" \
    'new-content'

append="$TMP_DIR/append"
printf 'first\n' > "$append"
printf '%s\n' "printf second >> $append" 'exit' | "$BIN"
assert_file_exact 'output append preserves existing content' "$append" \
    $'first\nsecond'

input="$TMP_DIR/input"
printf 'four' > "$input"
output=$(printf '%s\n' "wc -c < $input" 'exit' | "$BIN")
assert_contains 'input redirection supplies stdin' "$output" '4'

stderr_file="$TMP_DIR/stderr"
printf '%s\n' "sh -c 'printf error >&2' 2> $stderr_file" 'exit' |
    "$BIN"
assert_file_exact 'standard error redirection captures stderr' "$stderr_file" \
    'error'

dup_file="$TMP_DIR/dup"
printf '%s\n' \
    "sh -c 'printf out; printf err >&2' > $dup_file 2>&1" 'exit' |
    "$BIN"
assert_file_exact '2>&1 follows output redirection' "$dup_file" 'outerr'

reverse_file="$TMP_DIR/reverse"
reverse_error="$TMP_DIR/reverse-error"
reverse_stdout="$TMP_DIR/reverse-stdout"
printf '%s\n' \
    "sh -c 'printf out; printf err >&2' 2>&1 > $reverse_file" 'exit' |
    "$BIN" > "$reverse_stdout" 2> "$reverse_error"
assert_file_exact '2>&1 before > leaves stderr unchanged' "$reverse_file" 'out'
assert_file_exact '2>&1 before > sends stderr to original stdout' \
    "$reverse_stdout" 'err'
assert_file_exact 'reverse redirection leaves shell stderr empty' \
    "$reverse_error" ''

fd3="$TMP_DIR/fd3"
fd9="$TMP_DIR/fd9"
bash -c "exec 3>&-; printf '%s\\n' \"sh -c 'printf three >&3' 3> $fd3\" exit | '$BIN'"
bash -c "exec 9>&-; printf '%s\\n' \"sh -c 'printf nine >&9' 9> $fd9\" exit | '$BIN'"
assert_file_exact 'arbitrary descriptor 3 redirection' "$fd3" 'three'
assert_file_exact 'arbitrary descriptor 9 redirection' "$fd9" 'nine'

first="$TMP_DIR/first"
second="$TMP_DIR/second"
printf '%s\n' "printf ordered > $first > $second" 'exit' | "$BIN"
assert_file_exact 'ordered output leaves earlier destination empty' "$first" ''
assert_file_exact 'ordered output uses final destination' "$second" 'ordered'

marker="$TMP_DIR/marker"
missing="$TMP_DIR/missing-input"
set +e
printf '%s\n' "sh -c 'touch $marker' < $missing" |
    "$BIN" >"$TMP_DIR/failure.out" 2>"$TMP_DIR/failure.err"
failure_status=$?
set -e
if [ "$failure_status" -eq 126 ] && [ ! -e "$marker" ]; then
    pass 'redirection failure prevents command execution'
else
    fail 'redirection failure did not prevent command execution'
fi

printf '%s\n' "sh -c 'touch $marker' < $missing" \
    "printf recovered" 'exit' | "$BIN" >"$TMP_DIR/recovery.out" 2>/dev/null
assert_contains 'shell continues after redirection failure' \
    "$(cat "$TMP_DIR/recovery.out")" 'recovered'

isolated="$TMP_DIR/isolated"
printf '%s\n' "printf child > $isolated" 'printf parent' 'exit' |
    "$BIN" >"$TMP_DIR/parent.out"
assert_file_exact 'external redirection does not alter parent stdout' \
    "$TMP_DIR/parent.out" 'parent'
assert_file_exact 'child output remains in child destination' "$isolated" 'child'

output=$("$DRIVER" equal-open)
assert_contains 'open equal duplication succeeds through redirection_apply' \
    "$output" 'equal-open'

closed_error=$("$DRIVER" equal-closed 2>&1)
assert_contains 'closed equal duplication fails through redirection_apply' \
    "$closed_error" 'equal-closed-apply-failed'
assert_contains 'closed equal duplication reports the descriptor error' \
    "$closed_error" 'duplicate descriptor 3:'

open_destination="$TMP_DIR/open-destination"
exec 3>&-
"$DRIVER" open-destination "$open_destination"
assert_file_exact 'open returning destination descriptor is preserved' \
    "$open_destination" 'open-destination'

parent_output="$TMP_DIR/parent-output"
printf 'sentinel\n' > "$TMP_DIR/parent-stdout"
"$DRIVER" parent-success "$parent_output" > "$TMP_DIR/parent-stdout"
assert_file_exact 'parent output redirection reaches callback' "$parent_output" \
    'callback'
assert_file_exact 'parent descriptors restore after success' \
    "$TMP_DIR/parent-stdout" 'restored'

set +e
"$DRIVER" parent-failure "$TMP_DIR/parent-failure" > "$TMP_DIR/failure-stdout"
parent_failure_status=$?
set -e
if [ "$parent_failure_status" -eq 0 ]; then
    pass 'parent command failure is returned after restoration'
else
    fail 'parent command failure status was not preserved'
fi
assert_file_exact 'parent restoration follows command failure' \
    "$TMP_DIR/failure-stdout" 'restored'

"$DRIVER" partial-failure "$TMP_DIR/partial" "$TMP_DIR/missing" \
    > "$TMP_DIR/partial-stdout" 2> "$TMP_DIR/partial-stderr"
assert_file_exact 'partial parent redirection restores stdout' \
    "$TMP_DIR/partial-stdout" 'restored'
assert_file_exact 'partial parent redirection does not invoke callback' \
    "$TMP_DIR/partial" ''
assert_contains 'partial parent failure reports an error' \
    "$(cat "$TMP_DIR/partial-stderr")" 'minishell:'

"$DRIVER" closed-restore "$TMP_DIR/closed-parent" > "$TMP_DIR/closed-stdout"
assert_file_exact 'originally closed descriptor is restored closed' \
    "$TMP_DIR/closed-stdout" 'closed'
assert_file_exact 'closed parent descriptor receives callback output' \
    "$TMP_DIR/closed-parent" 'callback'

"$DRIVER" same-target "$TMP_DIR/same-first" "$TMP_DIR/same-second" \
    > "$TMP_DIR/same-stdout"
assert_file_exact 'multiple redirections leave first destination empty' \
    "$TMP_DIR/same-first" ''
assert_file_exact 'multiple redirections use final destination' \
    "$TMP_DIR/same-second" 'callback'
assert_file_exact 'same-target restoration succeeds' \
    "$TMP_DIR/same-stdout" 'restored'

"$DRIVER" collision ignored > "$TMP_DIR/collision-stdout"
assert_file_exact 'backup descriptor collision is avoided' \
    "$TMP_DIR/collision-stdout" 'collision'
"$DRIVER" closed-duplicate > "$TMP_DIR/closed-duplicate-stdout" \
    2> "$TMP_DIR/closed-duplicate-stderr"
pass 'closed duplication references remain closed after failure'
"$DRIVER" allocation-failure > "$TMP_DIR/allocation-stdout" \
    2> "$TMP_DIR/allocation-stderr"
assert_contains 'descriptor allocation failure is reported' \
    "$(cat "$TMP_DIR/allocation-stderr")" 'save descriptor'
"$DRIVER" buffered "$TMP_DIR/buffered" > "$TMP_DIR/buffered-stdout"
assert_file_exact 'buffered parent output is flushed before restoration' \
    "$TMP_DIR/buffered" 'buffered'
assert_file_exact 'buffered parent restoration returns stdout' \
    "$TMP_DIR/buffered-stdout" 'restored'

if command -v valgrind >/dev/null 2>&1; then
    printf '%s\n' "printf valgrind > $TMP_DIR/vg-output" 'exit' |
        valgrind --quiet --leak-check=full --track-fds=yes \
            --errors-for-leak-kinds=all --error-exitcode=99 "$BIN" >/dev/null
    valgrind --quiet --leak-check=full --track-fds=yes \
        --errors-for-leak-kinds=all --error-exitcode=99 \
        "$DRIVER" equal-open >/dev/null
    valgrind --quiet --leak-check=full --track-fds=yes \
        --errors-for-leak-kinds=all --error-exitcode=99 \
        "$DRIVER" equal-closed >/dev/null 2>/dev/null
    valgrind --quiet --leak-check=full --track-fds=yes \
        --errors-for-leak-kinds=all --error-exitcode=99 \
        "$DRIVER" collision ignored >/dev/null
    pass 'Valgrind memory and descriptor checks'
else
    echo 'SKIP: Valgrind is not installed'
fi

echo "Results: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
