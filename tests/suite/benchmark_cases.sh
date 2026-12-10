test_benchmark() {
    truncate -s 20971520 source.bin || return 1

    printf 'minishell benchmark test' |
        dd of=source.bin conv=notrunc status=none || return 1

    file_command mycat_bench source.bin copy \
        > benchmark.txt || {
            cat benchmark.txt
            return 1
        }

    cat benchmark.txt

    for suffix in \
        byte_sc \
        char_std \
        buf_sc_128B \
        buf_sc_1KiB \
        buf_sc_8KiB \
        buf_sc_64KiB \
        blk_std_128B \
        blk_std_1KiB \
        blk_std_8KiB \
        blk_std_64KiB
    do
        [[ -f "copy_$suffix" ]] || return 1

        cmp -s source.bin "copy_$suffix" || return 1
    done

    grep -Fxq 'Repetitions: 3' benchmark.txt || return 1

    awk -F '|' '
        function trim(s) {
            gsub(/^[ \t]+|[ \t]+$/, "", s)
            return s
        }

        BEGIN {
            expected["byte-SC:N/A"] = 1
            expected["char-STD:N/A"] = 1

            sizes[1] = "128 B"
            sizes[2] = "1 KiB"
            sizes[3] = "8 KiB"
            sizes[4] = "64 KiB"

            for (i = 1; i <= 4; i++) {
                expected["buf-SC:" sizes[i]] = 1
                expected["blk-STD:" sizes[i]] = 1
            }
        }

        $2 ~ /byte-SC|buf-SC|char-STD|blk-STD/ {
            split(trim($2), method, /[ \t]+/)
            key = method[1] ":" trim($3)

            if (!(key in expected)) bad = 1

            seen[key]++

            real = trim($4)
            user = trim($5)

            split(trim($6), sysstatus, /[ \t]+/)

            if (real !~ /^[0-9]+([.][0-9]+)?$/)
                bad = 1

            if (user !~ /^[0-9]+([.][0-9]+)?$/)
                bad = 1

            if (sysstatus[1] !~ /^[0-9]+([.][0-9]+)?$/)
                bad = 1

            if (sysstatus[2] != "OK")
                bad = 1
        }

        END {
            for (key in expected)
                if (seen[key] != 1) bad = 1

            exit bad ? 1 : 0
        }
    ' benchmark.txt
}