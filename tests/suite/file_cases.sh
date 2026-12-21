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

        # Negative integration coverage: each command must fail cleanly.
        if shell_input 'mylink missing-source bad-hardlink' > mylink-error.txt 2>&1; then
            return 1
        fi
        grep -Fq 'mylink:' mylink-error.txt || return 1
        [[ ! -e bad-hardlink ]] || return 1

        if shell_input 'mysymlink target missing-dir/bad-symlink' > mysymlink-error.txt 2>&1; then
            return 1
        fi
        grep -Fq 'mysymlink:' mysymlink-error.txt || return 1
        [[ ! -e missing-dir/bad-symlink && ! -L missing-dir/bad-symlink ]] || return 1

        if shell_input 'myunlink missing-unlink-target' > myunlink-error.txt 2>&1; then
            return 1
        fi
        grep -Fq 'myunlink:' myunlink-error.txt || return 1

        # Independently assert the undersized-source command's exit status.
        # Keep this separate from the later recovery session so a subsequent
        # missing-source failure cannot mask a zero status for this case.
        truncate -s 1024 undersized-source.bin || return 1
        local undersized_bench_rc=0
        shell_input 'mycat_bench undersized-source.bin undersized-failure-copy' \
            > undersized-bench.out 2> undersized-bench.err || undersized_bench_rc=$?

        [[ "$undersized_bench_rc" -ne 0 ]] || return 1
        grep -Fq 'minimum required is' undersized-bench.err || return 1
        [[ ! -e undersized-failure-copy_byte_sc ]] || return 1

        # mycat_bench must also leave the same shell session usable without
        # losing the parent-process umask after its failed command.
        local bench_rc=0
        shell_input \
            'myumask 0077' \
            'mycat_bench undersized-source.bin failed-copy' \
            'touch recovered-after-bench-failure.txt' \
            'myumask 0022' \
            'touch recovered-with-normal-mask.txt' \
            'mycat_bench missing-benchmark-source.bin failed-copy-final' \
            > mycat-bench-failure.out 2> mycat-bench-failure.err || bench_rc=$?

        [[ "$bench_rc" -ne 0 ]] || return 1
        grep -Fq 'minimum required is' mycat-bench-failure.err || return 1
        grep -Fq 'mycat_bench: stat source:' mycat-bench-failure.err || return 1
        [[ -f recovered-after-bench-failure.txt ]] || return 1
        [[ -f recovered-with-normal-mask.txt ]] || return 1
        [[ "$(stat -c '%a' recovered-after-bench-failure.txt)" == "600" ]] || return 1
        [[ "$(stat -c '%a' recovered-with-normal-mask.txt)" == "644" ]] || return 1
        [[ ! -e failed-copy_byte_sc && ! -e failed-copy-final_byte_sc ]] || return 1
    fi
}

test_unlink() {
    printf 'ABC123' > unlink.txt

    file_command myunlink unlink.txt > result.txt || return 1

    [[ ! -e unlink.txt && ! -L unlink.txt ]] || return 1

    grep -Fq 'first byte = 0x41' result.txt || return 1
    grep -Fq 'inode still alive' result.txt || return 1
    grep -Fq 'inode is eligible for reclamation' result.txt || return 1

    # Removing one hard-link name must not claim that the inode was released.
    printf 'HARDLINK' > linked-original.txt
    ln linked-original.txt linked-alias.txt || return 1
    file_command myunlink linked-alias.txt > linked-result.txt || return 1
    [[ ! -e linked-alias.txt && -f linked-original.txt ]] || return 1
    grep -Fq 'inode remains linked (1 link remains)' linked-result.txt || return 1
    [[ "$(cat linked-original.txt)" == 'HARDLINK' ]] || return 1

    # Exercise lseek() without changing the production command's behavior.
    "$LSEEK_TEST" || return 1
}
