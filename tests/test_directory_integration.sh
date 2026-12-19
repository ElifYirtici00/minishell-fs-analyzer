#!/usr/bin/env bash

set -uo pipefail

export LC_ALL=C
export PATH=/usr/bin:/bin

ROOT=$(cd "$(dirname "$0")/.." && pwd)

TMP=$(mktemp -d /tmp/directory_integration.XXXXXX) || exit 1

trap 'rm -rf -- "$TMP"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

BIN="$TMP/minishell"

PASS=0
FAIL=0
RC=0

echo "=== Directory and Inode Integration Tests ==="
echo "Git commit: $(git -C "$ROOT" rev-parse HEAD)"
echo "Temporary workspace: $TMP"

gcc -Wall -Wextra -Wpedantic -Werror \
    -I"$ROOT/include" \
    "$ROOT"/src/*.c \
    -o "$BIN" || exit 1

echo "PASS: Warning-free compilation"

cd "$TMP" || exit 1

mkdir -p tree/sub || exit 1

truncate -s 1000 tree/a.txt || exit 1
truncate -s 2000 tree/sub/b.txt || exit 1
truncate -s 24 tree/.hidden || exit 1

touch tree/run.sh || exit 1
chmod 755 tree/run.sh || exit 1

ln tree/a.txt tree/sub/hardlink.txt || exit 1
ln -s a.txt tree/link || exit 1
ln -s missing tree/broken || exit 1
ln -s .. tree/sub/loop || exit 1

run_shell() {
    RC=0

    printf '\nCommands:\n'
    printf '  %s\n' "$@"

    printf '%s\n' "$@" |
        timeout 30 "$BIN" > stdout.txt 2> stderr.txt ||
        RC=$?

    echo "Actual status: $RC"

    echo "Standard output:"
    cat stdout.txt

    echo "Standard error:"
    cat stderr.txt
}

check() {
    local description="$1"
    shift

    if "$@"; then
        echo "PASS: $description"
        PASS=$((PASS + 1))
    else
        echo "FAIL: $description"
        FAIL=$((FAIL + 1))
    fi
}

check_total() {
    grep -Eq "^Total: $1 bytes " "$2"
}

# T01: File classification and ordering

printf '%s\n' \
    'a.txt' \
    'broken@' \
    'link@' \
    'run.sh*' \
    'sub/' > expected_myls.txt

run_shell 'myls -F tree'

check "myls success status" test "$RC" -eq 0

check "myls classification and ordering" \
    cmp -s expected_myls.txt stdout.txt

check "myls produces no errors" \
    test ! -s stderr.txt

# T02: Default inode deduplication

run_shell 'mydu tree'

check "mydu success status" test "$RC" -eq 0

check "mydu unique logical size is 3024 bytes" \
    check_total 3024 stdout.txt

check "mydu counts five regular-file entries" \
    grep -Fxq 'Files: 5' stdout.txt

check "mydu counts two directories" \
    grep -Fxq 'Directories: 2' stdout.txt

check "mydu has zero traversal errors" \
    grep -Fxq 'Errors: 0' stdout.txt

# T03: No deduplication mode

run_shell 'mydu -n tree'

check "mydu -n success status" test "$RC" -eq 0

check "mydu -n logical size is 4024 bytes" \
    check_total 4024 stdout.txt

check "mydu -n counts five regular-file entries" \
    grep -Fxq 'Files: 5' stdout.txt

check "mydu -n has zero traversal errors" \
    grep -Fxq 'Errors: 0' stdout.txt

# T04: Hard-link and symlink verification

check "Hard-link device and inode identity" \
    test "$(stat -c '%d:%i' tree/a.txt)" = \
         "$(stat -c '%d:%i' tree/sub/hardlink.txt)"

run_shell 'mydu tree/link'

check "mydu rejects symbolic-link root" \
    test "$RC" -eq 1

check "Symbolic-link root error is reported" \
    test -s stderr.txt

# T05: Invalid arguments and paths

run_shell 'myls -X tree'

check "myls rejects unsupported option" \
    test "$RC" -eq 1

check "myls argument error is reported" \
    test -s stderr.txt

run_shell 'myls -F missing'

check "myls rejects nonexistent directory" \
    test "$RC" -eq 1

run_shell 'mydu -x tree'

check "mydu rejects unsupported option" \
    test "$RC" -eq 1

run_shell 'mydu tree/a.txt'

check "mydu rejects regular-file root" \
    test "$RC" -eq 1

run_shell 'mydu missing'

check "mydu rejects nonexistent directory" \
    test "$RC" -eq 1

# T06: Output redirection

run_shell 'myls -F tree > listing.txt'

check "myls redirection success status" \
    test "$RC" -eq 0

check "myls redirected output is correct" \
    cmp -s listing.txt expected_myls.txt

check "myls original stdout remains empty" \
    test ! -s stdout.txt

run_shell 'mydu tree > size.txt'

check "mydu redirection success status" \
    test "$RC" -eq 0

check "mydu redirected total is correct" \
    check_total 3024 size.txt

check "mydu original stdout remains empty" \
    test ! -s stdout.txt

# T07: Error redirection

run_shell 'mydu missing 2> error.txt'

check "Redirected failure status is preserved" \
    test "$RC" -eq 1

check "Diagnostic reaches redirected stderr" \
    test -s error.txt

check "Original stderr remains empty" \
    test ! -s stderr.txt

# T08: Error recovery

run_shell \
    'mydu missing' \
    'myls -F tree' \
    'printf recovered'

check "Shell continues after directory command error" \
    test "$RC" -eq 0

check "Recovery marker is present" \
    grep -Fxq recovered stdout.txt

check "Previous command error is reported" \
    test -s stderr.txt

# T09: Failed redirection

run_shell 'mydu tree > missing/output.txt'

check "Failed redirection returns status 126" \
    test "$RC" -eq 126

check "Failed redirection prevents command output" \
    test ! -s stdout.txt

run_shell \
    'mydu tree > missing/output.txt' \
    'printf redirection-recovered'

check "Shell recovers after redirection failure" \
    test "$RC" -eq 0

check "Redirection recovery marker is present" \
    grep -Fxq redirection-recovered stdout.txt

echo
echo "=== Final Results ==="
echo "Passed: $PASS"
echo "Failed: $FAIL"

[[ "$FAIL" -eq 0 ]]