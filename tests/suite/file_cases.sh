test_file_operations() {
    printf 'original-content' > original.txt

    file_command mylink original.txt hardlink.txt || return 1

    [[ "$(stat -c '%d:%i' original.txt)" == \
       "$(stat -c '%d:%i' hardlink.txt)" ]] || return 1

    file_command mysymlink original.txt symlink.txt || return 1

    [[ -L symlink.txt ]] || return 1
    [[ "$(readlink symlink.txt)" == "original.txt" ]] || return 1

    file_command myreadlink symlink.txt > readlink.txt || return 1

    grep -Fxq 'symlink.txt -> original.txt' readlink.txt || return 1

    file_command mychmod 0600 original.txt || return 1

    [[ "$(stat -c '%a' original.txt)" == "600" ]] || return 1

    if [[ "$MODE" == "partial" ]]; then
        printf '%s\n' \
            'myumask 0077' \
            'myumask 0022' \
            'exit' | "$DRIVER" > mask.txt || return 1

        grep -Fq 'umask changed from 0077 to 0022' mask.txt
    else
        shell_input \
            'myumask 0077' \
            'touch restricted.txt' \
            'myumask 0022' \
            'touch normal.txt' || return 1

        [[ "$(stat -c '%a' restricted.txt)" == "600" ]] || \
            return 1

        [[ "$(stat -c '%a' normal.txt)" == "644" ]] || return 1

        # Built-in stdout redirection and append.
        shell_input 'myreadlink symlink.txt > redirected.txt' || return 1
        shell_input 'myreadlink symlink.txt >> redirected.txt' || return 1
        [[ "$(wc -l < redirected.txt)" -eq 2 ]] || return 1
        grep -Fq 'symlink.txt -> original.txt' redirected.txt || return 1

        # Built-in stderr redirection and non-zero status.
        if shell_input 'myreadlink missing-link 2> error.txt'; then
            return 1
        fi
        grep -Fq 'myreadlink:' error.txt || return 1

        # A failed command must not stop the following command.
        shell_input 'mylink missing-source bad-link' 'touch after-failure.txt' || return 1
        [[ -f after-failure.txt ]] || return 1
    fi
}

test_unlink() {
    printf 'ABC123' > unlink.txt

    file_command myunlink unlink.txt > result.txt || return 1

    [[ ! -e unlink.txt && ! -L unlink.txt ]] || return 1

    grep -Fq 'first byte = 0x41' result.txt || return 1
    grep -Fq 'inode still alive' result.txt
}
