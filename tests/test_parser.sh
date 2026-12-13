#!/usr/bin/env bash

set -eu

cd "$(dirname "$0")/.."

TMP_DIR=$(mktemp -d)
BIN="$TMP_DIR/parser"

trap 'rm -rf -- "$TMP_DIR"' EXIT

fail() {
    echo "FAIL: $1"
    exit 1
}

run_parser() {
    printf '%s\n' "$1" | "$BIN"
}

assert_contains() {
    local output=$1
    local expected=$2
    local description=$3

    grep -Fqx "$expected" <<< "$output" ||
        fail "$description: expected '$expected', got '$output'"
    echo "PASS: $description"
}

assert_exact() {
    local actual=$1
    local expected=$2
    local description=$3

    if [[ "$actual" != "$expected" ]]; then
        fail "$description: complete structure differs"
    fi
    echo "PASS: $description"
}

gcc -Wall -Wextra -Wpedantic -Werror -Iinclude \
    src/shell.c src/redirection.c src/dir_manager.c src/file_ops.c \
    tests/parser_main.c -o "$BIN"

assert_contains "$(run_parser '')" 'ARGC=0' \
    'empty input'
assert_contains "$(run_parser $'   \t  ')" 'ARGC=0' \
    'whitespace-only input'

assert_exact "$(run_parser '')" \
    $'STATUS=OK\nARGC=0\nARGV_NULL=1\nREDIR_COUNT=0' \
    'empty command structure and NULL termination'
assert_exact "$(run_parser $'  echo\t  one   two  ')" \
    $'STATUS=OK\nARGC=3\nARGV_NULL=1\nARG[0]=echo\nARG[1]=one\nARG[2]=two\nREDIR_COUNT=0' \
    'spaces and tabs structure'
assert_contains "$(run_parser 'echo')" 'ARG[0]=echo' \
    'command without arguments'
assert_contains "$(run_parser 'echo one two')" 'ARG[1]=one' \
    'multiple arguments'
assert_contains "$(run_parser "echo 'hello world'")" 'ARG[1]=hello world' \
    'single-quoted argument'
assert_contains "$(run_parser 'echo "hello world"')" 'ARG[1]=hello world' \
    'double-quoted argument'
assert_contains "$(run_parser 'echo "" \"\"')" 'ARGC=3' \
    'quoted empty arguments'
assert_contains "$(run_parser 'echo "a>b"')" 'ARG[1]=a>b' \
    'quoted redirection character'
assert_exact "$(run_parser 'echo ab"cd"ef')" \
    $'STATUS=OK\nARGC=2\nARGV_NULL=1\nARG[0]=echo\nARG[1]=abcdef\nREDIR_COUNT=0' \
    'adjacent quoted and unquoted segments'
assert_exact "$(run_parser 'echo "" ""')" \
    $'STATUS=OK\nARGC=3\nARGV_NULL=1\nARG[0]=echo\nARG[1]=\nARG[2]=\nREDIR_COUNT=0' \
    'quoted empty argument structure'

assert_exact "$(run_parser 'command > output.txt 2>&1')" \
    $'STATUS=OK\nARGC=1\nARGV_NULL=1\nARG[0]=command\nREDIR_COUNT=2\nREDIR[0]=output-truncate,target=1,source=-1,path=output.txt\nREDIR[1]=duplicate,target=2,source=1,path=-' \
    'stdout redirection followed by stderr duplication'
assert_exact "$(run_parser 'command 2>&1 > output.txt')" \
    $'STATUS=OK\nARGC=1\nARGV_NULL=1\nARG[0]=command\nREDIR_COUNT=2\nREDIR[0]=duplicate,target=2,source=1,path=-\nREDIR[1]=output-truncate,target=1,source=-1,path=output.txt' \
    'stderr duplication followed by stdout redirection'
assert_exact "$(run_parser 'command first >out second 9>fd9')" \
    $'STATUS=OK\nARGC=3\nARGV_NULL=1\nARG[0]=command\nARG[1]=first\nARG[2]=second\nREDIR_COUNT=2\nREDIR[0]=output-truncate,target=1,source=-1,path=out\nREDIR[1]=output-truncate,target=9,source=-1,path=fd9' \
    'redirections mixed with ordinary arguments'
assert_exact "$(run_parser 'echo > "|file"')" \
    $'STATUS=OK\nARGC=1\nARGV_NULL=1\nARG[0]=echo\nREDIR_COUNT=1\nREDIR[0]=output-truncate,target=1,source=-1,path=|file' \
    'quoted pipe in overwrite filename'
assert_exact "$(run_parser "echo >> '|file'")" \
    $'STATUS=OK\nARGC=1\nARGV_NULL=1\nARG[0]=echo\nREDIR_COUNT=1\nREDIR[0]=output-append,target=1,source=-1,path=|file' \
    'quoted pipe in append filename'

output=$(run_parser 'echo hi > out 2>err 2>>log < in 3>fd 9>fd9 2>&1')
assert_contains "$output" 'ARGC=2' 'redirections removed from arguments'
assert_contains "$output" \
    'REDIR[0]=output-truncate,target=1,source=-1,path=out' \
    'overwrite redirection'
assert_contains "$output" \
    'REDIR[1]=output-truncate,target=2,source=-1,path=err' \
    'standard-error redirection'
assert_contains "$output" \
    'REDIR[2]=output-append,target=2,source=-1,path=log' \
    'append redirection'
assert_contains "$output" \
    'REDIR[3]=input,target=0,source=-1,path=in' \
    'input redirection'
assert_contains "$output" \
    'REDIR[4]=output-truncate,target=3,source=-1,path=fd' \
    'descriptor 3 redirection'
assert_contains "$output" \
    'REDIR[5]=output-truncate,target=9,source=-1,path=fd9' \
    'descriptor 9 redirection'
assert_contains "$output" \
    'REDIR[6]=duplicate,target=2,source=1,path=-' \
    'descriptor duplication'

for input in 'echo >' 'echo <' 'echo 2>&' 'echo <&1' 'echo <|file' \
             'echo 2<file' 'echo 3<input.txt' 'echo >|file' 'echo >>|file' \
             'echo 2>|file' 'echo 3>|file' 'echo 2>&|file' 'echo 3>&1' \
             'echo 2>&10' 'echo 2>&1x' 'echo 2>&1|file' \
             'echo 999999999999999999999>file' 'echo "unterminated' \
             'echo good >out 3<input.txt'; do
    error_output="$TMP_DIR/parser-error"
    if printf '%s\n' "$input" | "$BIN" >"$error_output" 2>&1; then
        rm -f -- "$error_output"
        fail "malformed input accepted: $input"
    fi
    grep -Fq 'STATUS=ERROR' "$error_output" ||
        fail "missing descriptive error: $input"
    rm -f -- "$error_output"
    echo "PASS: rejected malformed input: $input"
done

if command -v valgrind >/dev/null 2>&1; then
    printf '%s\n' 'echo "memory test" > output' |
        valgrind --quiet --leak-check=full \
            --errors-for-leak-kinds=all --error-exitcode=99 \
            "$BIN" >/dev/null
    echo "PASS: Valgrind memory cleanup"

    for input in 'echo good >out 3<input.txt' 'echo good 2>&1x'; do
        if printf '%s\n' "$input" |
            valgrind --quiet --leak-check=full \
                --errors-for-leak-kinds=all --error-exitcode=99 \
                "$BIN" >/dev/null 2>&1; then
            fail "malformed input unexpectedly succeeded under Valgrind: $input"
        fi
        echo "PASS: Valgrind malformed cleanup: $input"
    done
else
    echo "SKIP: Valgrind is not installed"
fi

echo "All parser tests passed."
