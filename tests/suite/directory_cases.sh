test_myls() {
    if [[ "$MODE" == "partial" ]]; then
        bash "$ROOT/tests/test_myls.sh"
        return $?
    fi

    mkdir -p tree/folder || return 1

    touch tree/normal.txt tree/script.sh || return 1

    chmod 644 tree/normal.txt || return 1
    chmod 755 tree/script.sh || return 1

    ln -s folder tree/link || return 1
    ln -s missing tree/broken || return 1

    shell_input 'myls -F tree' > actual.txt || return 1

    printf '%s\n' \
        'broken@' \
        'folder/' \
        'link@' \
        'normal.txt' \
        'script.sh*' > expected.txt

    cmp -s expected.txt actual.txt
}

test_mydu() {
    if [[ "$MODE" == "partial" ]]; then
        bash "$ROOT/tests/test_mydu.sh"
        return $?
    fi

    mkdir -p tree/sub || return 1

    truncate -s 1000 tree/a.txt || return 1
    truncate -s 2000 tree/sub/b.txt || return 1

    ln tree/a.txt tree/sub/hardlink.txt || return 1
    ln -s a.txt tree/link || return 1
    ln -s .. tree/sub/loop || return 1

    shell_input 'mydu tree' > default.txt || return 1
    shell_input 'mydu -n tree' > no_dedup.txt || return 1

    grep -Fxq 'Total: 3000 bytes (2.93 KiB)' \
        default.txt || return 1

    grep -Fxq 'Total: 4000 bytes (3.91 KiB)' \
        no_dedup.txt || return 1

    for output in default.txt no_dedup.txt; do
        grep -Fxq 'Files: 3' "$output" || return 1
        grep -Fxq 'Directories: 2' "$output" || return 1
        grep -Fxq 'Errors: 0' "$output" || return 1
    done
}