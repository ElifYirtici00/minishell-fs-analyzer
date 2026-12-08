#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
BIN=${MINISHELL_BIN:-$ROOT_DIR/minishell}
RESULTS=${RESULTS_FILE:-$ROOT_DIR/experiments/e1/results.csv}

if [ ! -x "$BIN" ]; then
    printf 'Executable not found: %s\nRun "make" at the repository root first.\n' "$BIN" >&2
    exit 1
fi

mkdir -p "$(dirname "$RESULTS")"
printf '%s\n' 'Scenario,Run number,Redirection order,Captured stdout,Captured stderr,Output file contents,Exit status,Correctness result' > "$RESULTS"
exec 3>>"$RESULTS"

csv_field() {
    local value=$1
    value=${value//\"/\"\"}
    printf '"%s"' "$value"
}

run_scenario() {
    local scenario=$1
    local order=$2
    local redirections=$3
    local expected_stdout=$4
    local expected_stderr=$5
    local expected_file=$6
    local run

    for run in 1 2 3; do
        local run_dir
        local stdout_file
        local stderr_file
        local output_file
        local status
        local captured_stdout
        local captured_stderr
        local captured_file
        local correctness
        local actual_redirections

        run_dir=$(mktemp -d)
        stdout_file=$run_dir/stdout
        stderr_file=$run_dir/stderr
        output_file=$run_dir/out.txt
        actual_redirections=${redirections//out.txt/$output_file}
        trap 'rm -rf -- "$run_dir"' RETURN

        printf '%s\n' "sh -c 'printf stdout; printf stderr >&2' $actual_redirections" exit |
            "$BIN" >"$stdout_file" 2>"$stderr_file" || status=$?
        status=${status:-0}

        captured_stdout=$(<"$stdout_file")
        captured_stderr=$(<"$stderr_file")
        captured_file=''
        if [ -e "$output_file" ]; then
            captured_file=$(<"$output_file")
        fi

        if [ "$captured_stdout" = "$expected_stdout" ] &&
            [ "$captured_stderr" = "$expected_stderr" ] &&
            [ "$captured_file" = "$expected_file" ] &&
            [ "$status" -eq 0 ]; then
            correctness=correct
        else
            correctness=unexpected
        fi

        csv_field "$scenario" >&3; printf ',' >&3
        printf '%s,' "$run" >&3
        csv_field "$order" >&3; printf ',' >&3
        csv_field "$captured_stdout" >&3; printf ',' >&3
        csv_field "$captured_stderr" >&3; printf ',' >&3
        csv_field "$captured_file" >&3; printf ',' >&3
        printf '%s,' "$status" >&3
        csv_field "$correctness" >&3
        printf '\n' >&3
        trap - RETURN
        rm -rf -- "$run_dir"
    done
}

run_scenario \
    'A' \
    '> out.txt 2>&1' \
    '> out.txt 2>&1' \
    '' \
    '' \
    'stdoutstderr'

run_scenario \
    'B' \
    '2>&1 > out.txt' \
    '2>&1 > out.txt' \
    'stderr' \
    '' \
    'stdout'
