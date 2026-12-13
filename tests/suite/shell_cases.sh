test_external() {
    local output rc=0

    output=$(shell_input \
        "sh -c 'sleep 0.1; printf waited > marker'" \
        "cat marker") || return 1

    [[ "$output" == "waited" ]] || return 1

    shell_input "sh -c 'exit 7'" || rc=$?

    [[ "$rc" -eq 7 ]]
}

test_overwrite_append() {
    printf 'old' > output.txt

    shell_input 'printf new > output.txt' || return 1

    expect_file output.txt new || return 1

    shell_input 'printf added >> output.txt' || return 1

    expect_file output.txt newadded
}

test_input() {
    printf 'input-content' > input.txt

    shell_input 'cat < input.txt' > actual.txt || return 1

    cmp -s input.txt actual.txt
}

test_redirection_order() {
    shell_input \
        "sh -c 'printf out; printf err >&2' > combined.txt 2>&1" \
        || return 1

    expect_file combined.txt outerr || return 1

    shell_input \
        "sh -c 'printf out; printf err >&2' 2>&1 > reversed.txt" \
        > captured.txt 2> errors.txt || return 1

    expect_file reversed.txt out || return 1
    expect_file captured.txt err || return 1

    [[ ! -s errors.txt ]]
}

test_arbitrary_fd() {
    shell_input \
        "sh -c 'printf three >&3' 3> fd3.txt" \
        "sh -c 'printf nine >&9' 9> fd9.txt" \
        || return 1

    expect_file fd3.txt three || return 1
    expect_file fd9.txt nine
}