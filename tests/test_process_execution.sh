#!/usr/bin/env bash

set -euo pipefail

cd "$(dirname "$0")/.."

TMP_DIR=$(mktemp -d)
BIN="$TMP_DIR/minishell"
trap 'rm -rf -- "$TMP_DIR"' EXIT

PASS=0
FAIL=0

fail() {
    echo "FAIL: $1" >&2
    FAIL=$((FAIL + 1))
}

pass() {
    echo "PASS: $1"
    PASS=$((PASS + 1))
}

assert_contains() {
    local description=$1
    local output=$2
    local expected=$3

    if grep -Fqx "$expected" <<< "$output"; then
        pass "$description"
    else
        fail "$description: expected '$expected', got '$output'"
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
        fail "$description: expected status $expected, got $actual"
    fi
}

gcc -Wall -Wextra -Wpedantic -Werror -Iinclude \
    src/shell.c src/main.c -o "$BIN"
pass 'warning-free shell compilation'

output=$(printf '%s\n' 'printf hello' 'exit' | "$BIN")
assert_contains 'successful external command' "$output" 'hello'

output=$(printf '%s\n' 'printf "%s|%s|%s\n" one "two words" three' 'exit' |
    "$BIN")
assert_contains 'multiple and quoted arguments are preserved' "$output" \
    'one|two words|three'

assert_status 'command-not-found status' 127 \
    bash -c "printf '%s\\n' 'definitely-not-a-command' | '$BIN'"

output=$(printf '%s\n' 'definitely-not-a-command' 'printf continued' 'exit' |
    "$BIN" 2>"$TMP_DIR/not-found.err")
assert_contains 'execution continues after command-not-found' "$output" 'continued'
assert_contains 'command-not-found is reported' "$(cat "$TMP_DIR/not-found.err")" \
    'minishell: definitely-not-a-command: No such file or directory'

assert_status 'nonzero child exit status' 7 \
    bash -c "printf '%s\\n' \"sh -c 'exit 7'\" | '$BIN'"

assert_status 'signal-terminated child status' 143 \
    bash -c "printf '%s\\n' \"sh -c 'kill -TERM \\\$\\$'\" | '$BIN'"

output=$(printf '%s\n' 'echo "unterminated' 'printf parser-recovered' 'exit' |
    "$BIN" 2>"$TMP_DIR/parser.err")
assert_contains 'execution continues after parser error' "$output" 'parser-recovered'
assert_contains 'parser error is reported' "$(cat "$TMP_DIR/parser.err")" \
    'minishell: syntax error: unclosed " quote'

output=$(printf '  \t  \n\nexit\n' | "$BIN")
if [ -z "$output" ]; then
    pass 'empty and whitespace-only commands are ignored'
else
    fail "empty and whitespace-only commands produced output: $output"
fi

assert_status 'EOF exits cleanly' 0 bash -c "printf '%s\\n' 'true' | '$BIN'"

redirection_target="$TMP_DIR/should-not-exist"
set +e
printf '%s\n' "printf ignored > $redirection_target" |
    "$BIN" >"$TMP_DIR/redirection.out" 2>"$TMP_DIR/redirection.err"
redirection_status=$?
set -e
if [ "$redirection_status" -eq 2 ] && [ ! -e "$redirection_target" ]; then
    pass 'redirections are explicitly deferred without being ignored'
else
    fail 'redirections were not rejected by the Issue #8 interim behavior'
fi

commands=()
for _ in $(seq 1 25); do
    commands+=("true")
done
commands+=("printf repeated" "exit")
output=$(printf '%s\n' "${commands[@]}" | "$BIN")
assert_contains 'repeated execution completes and reaps children' "$output" 'repeated'

if command -v valgrind >/dev/null 2>&1; then
    printf '%s\n' 'printf valgrind' 'exit' |
        valgrind --quiet --leak-check=full --errors-for-leak-kinds=all \
            --error-exitcode=99 "$BIN" >/dev/null
    pass 'Valgrind repeated shell cleanup'
else
    echo 'SKIP: Valgrind is not installed'
fi

echo "Results: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
