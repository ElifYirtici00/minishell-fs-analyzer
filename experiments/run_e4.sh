#!/usr/bin/env bash
# Reproducible E4 runner. Run from any directory inside the repository.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
OUT_DIR="${1:-experiments/e4-results}"
mkdir -p "$OUT_DIR"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

DRIVER="$TMP/file_ops_driver"
SRC="$TMP/e4-source.bin"
CSV="$OUT_DIR/e4-raw.csv"
MEANS="$OUT_DIR/e4-means.csv"
ENV="$OUT_DIR/e4-environment.txt"

gcc -Wall -Wextra -Wpedantic -Werror -Iinclude \
    tests/file_ops_driver.c src/file_ops.c -o "$DRIVER"
"$DRIVER" --create-src "$SRC" $((20 * 1024 * 1024))

{
    echo "Date: $(date -Is)"
    echo "OS: $(uname -a)"
    echo "CPU: $(grep -m1 'model name' /proc/cpuinfo 2>/dev/null | cut -d: -f2- | xargs || true)"
    echo "Filesystem: $(df -T "$TMP" | tail -n 1)"
    echo "Source bytes: $(stat -c %s "$SRC")"
    echo "Timing: CLOCK_MONOTONIC for real time; getrusage(RUSAGE_SELF) for user/system CPU time"
    echo "Timing scope: copy method only; timer stops after output close and before byte-for-byte verification"
    echo "Verification: bench_copy verifies output after timing; runner performs a second byte-for-byte verification"
} > "$ENV"

echo "method,buffer_bytes,repetition,real_s,user_s,sys_s,bytes_out,verified" > "$CSV"

run_case() {
    local method="$1" label="$2" buffer="$3" repetition="$4"
    local target="$TMP/out-${method}-${buffer}-${repetition}"
    local output rc tag real user sys bytes verified

    set +e
    output=$("$DRIVER" --bench-copy "$SRC" "$target" "$method" "$buffer" 2>"$TMP/run.err")
    rc=$?
    set -e

    if [ "$rc" -ne 0 ]; then
        cat "$TMP/run.err" >&2
        echo "Benchmark failed: $label buffer=$buffer repetition=$repetition" >&2
        return 1
    fi

    IFS=, read -r tag real user sys bytes verified <<< "$output"
    if [ "$tag" != "RESULT" ] || [ "$verified" != "1" ]; then
        echo "Invalid benchmark result: $output" >&2
        return 1
    fi

    if ! "$DRIVER" --verify "$SRC" "$target" >/dev/null; then
        echo "Post-run verification failed: $label buffer=$buffer repetition=$repetition" >&2
        return 1
    fi

    printf '%s,%s,%s,%s,%s,%s,%s,yes\\n' \
        "$label" "$buffer" "$repetition" "$real" "$user" "$sys" "$bytes" >> "$CSV"
}

# Byte-level read/write and fgetc/fputc do not use a configurable block size.
for repetition in 1 2 3; do
    run_case 0 byte-read-write 1 "$repetition"
    run_case 2 fgetc-fputc 1 "$repetition"
done

# Buffered read/write and fread/fwrite use every required buffer size.
for method in 1 3; do
    if [ "$method" -eq 1 ]; then
        label=buffered-read-write
    else
        label=fread-fwrite
    fi
    for buffer in 128 1024 8192 65536; do
        for repetition in 1 2 3; do
            run_case "$method" "$label" "$buffer" "$repetition"
        done
    done
done

awk -F, 'BEGIN {
    OFS=","
    print "method","buffer_bytes","runs","mean_real_s","mean_user_s","mean_sys_s","bytes_out"
}
NR > 1 {
    key=$1 OFS $2
    n[key]++
    real[key]+=$4
    user[key]+=$5
    sys[key]+=$6
    bytes[key]+=$7
}
END {
    for (key in n) {
        split(key, fields, OFS)
        printf "%s,%s,%d,%.9f,%.9f,%.9f,%.0f\\n", fields[1], fields[2], n[key], \
            real[key]/n[key], user[key]/n[key], sys[key]/n[key], bytes[key]/n[key]
    }
}' "$CSV" > "$MEANS"

echo "E4 raw data: $CSV"
echo "E4 means: $MEANS"
echo "Environment: $ENV"
