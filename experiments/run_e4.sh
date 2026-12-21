#!/usr/bin/env bash
# Reproducible E4 runner. Run from any directory inside the repository.
set -euo pipefail
export LC_ALL=C

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

# Keep verified run #4 evidence under experiments/e4-results untouched.
# New local runs go to a separate, replaceable output directory by default.
OUT_DIR="${1:-experiments/e4-runs/latest}"
mkdir -p "$OUT_DIR"
OUT_DIR=$(cd "$OUT_DIR" && pwd)
if [[ "$OUT_DIR" == "$ROOT/experiments/e4-results" ]]; then
    echo "Refusing to overwrite the committed, independently verified E4 run #4 evidence." >&2
    echo "Choose a separate output directory (the default is experiments/e4-runs/latest)." >&2
    exit 2
fi

# A failed rerun must never leave stale CSV/environment files in its output
# directory. The workflow uses a fresh run-specific directory as well.
rm -f -- "$OUT_DIR/e4-raw.csv" "$OUT_DIR/e4-means.csv" "$OUT_DIR/e4-environment.txt"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

DRIVER="$TMP/file_ops_driver"
SRC="$TMP/e4-source.bin"
CSV="$OUT_DIR/e4-raw.csv"
MEANS="$OUT_DIR/e4-means.csv"
MEANS_UNSORTED="$TMP/e4-means-unsorted.csv"
ENV="$OUT_DIR/e4-environment.txt"
EXPECTED_BYTES=$((20 * 1024 * 1024))

gcc -Wall -Wextra -Wpedantic -Werror -Iinclude \
    tests/file_ops_driver.c src/file_ops.c -o "$DRIVER"
"$DRIVER" --create-src "$SRC" "$EXPECTED_BYTES"

{
    echo "Date: $(date -Is)"
    echo "OS: $(uname -a)"
    echo "CPU: $(grep -m1 'model name' /proc/cpuinfo 2>/dev/null | cut -d: -f2- | xargs || true)"
    echo "Filesystem: $(df -T "$TMP" | tail -n 1)"
    echo "Source bytes: $(stat -c %s "$SRC")"
    echo "Timing: CLOCK_MONOTONIC for real time; getrusage(RUSAGE_SELF) for user/system CPU time"
    echo "Destination preparation: bench_copy creates/truncates the destination before timing; the selected copy method opens/truncates it again inside the timed interval"
    echo "Timing scope: selected copy method, including source/destination open, transfer, flush/close where applicable; excludes verification"
    echo "Timed stdio flush: fflush(destination) and fclose(destination) are included for fgetc/fputc and fread/fwrite methods"
    echo "Page-cache policy: source is read once before every measured run; results represent warm-cache copy latency"
    echo "Durability: no fsync is included; results do not represent durable-write latency"
    echo "Verification: benchmark and runner both perform byte-for-byte verification after timing"
} > "$ENV"

echo "method,buffer_bytes,repetition,real_s,user_s,sys_s,bytes_out,verified" > "$CSV"

run_case() {
    local method="$1" label="$2" buffer="$3" repetition="$4"
    local target="$TMP/out-${method}-${buffer}-${repetition}"
    local output rc
    local -a fields

    # Prime the source page cache consistently; this work is outside the timer.
    cat "$SRC" > /dev/null

    set +e
    output=$("$DRIVER" --bench-copy "$SRC" "$target" "$method" "$buffer" 2>"$TMP/run.err")
    rc=$?
    set -e

    if [ "$rc" -ne 0 ]; then
        cat "$TMP/run.err" >&2
        echo "Benchmark failed: $label buffer=$buffer repetition=$repetition" >&2
        return 1
    fi

    IFS=, read -r -a fields <<< "$output"
    if [ "${#fields[@]}" -ne 6 ] ||
       [ "${fields[0]}" != "RESULT" ] ||
       [ "${fields[5]}" != "1" ]; then
        echo "Invalid benchmark result: $output" >&2
        return 1
    fi

    for value in "${fields[1]}" "${fields[2]}" "${fields[3]}"; do
        if [[ ! "$value" =~ ^[0-9]+([.][0-9]+)?$ ]]; then
            echo "Invalid timing value in benchmark result: $output" >&2
            return 1
        fi
    done

    if [[ ! "${fields[4]}" =~ ^[0-9]+$ ]] ||
       [ "${fields[4]}" -ne "$EXPECTED_BYTES" ]; then
        echo "Unexpected output byte count in benchmark result: $output" >&2
        return 1
    fi

    if ! "$DRIVER" --verify "$SRC" "$target" >/dev/null; then
        echo "Post-run verification failed: $label buffer=$buffer repetition=$repetition" >&2
        return 1
    fi

    printf '%s,%s,%s,%s,%s,%s,%s,yes\n' \
        "$label" "$buffer" "$repetition" \
        "${fields[1]}" "${fields[2]}" "${fields[3]}" "${fields[4]}" >> "$CSV"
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

# Validate the complete experiment before producing any means.
awk -F, -v expected_bytes="$EXPECTED_BYTES" '
BEGIN {
    expected["byte-read-write:1"] = 1
    expected["fgetc-fputc:1"] = 1
    sizes[1] = 128
    sizes[2] = 1024
    sizes[3] = 8192
    sizes[4] = 65536
    for (i = 1; i <= 4; i++) {
        expected["buffered-read-write:" sizes[i]] = 1
        expected["fread-fwrite:" sizes[i]] = 1
    }
}
NR == 1 {
    if ($0 != "method,buffer_bytes,repetition,real_s,user_s,sys_s,bytes_out,verified")
        bad = 1
    next
}
NF != 8 { bad = 1; next }
{
    key = $1 ":" $2
    if (!(key in expected)) bad = 1
    if ($3 !~ /^[123]$/) bad = 1
    if ($4 !~ /^[0-9]+([.][0-9]+)?$/ ||
        $5 !~ /^[0-9]+([.][0-9]+)?$/ ||
        $6 !~ /^[0-9]+([.][0-9]+)?$/) bad = 1
    if ($7 !~ /^[0-9]+$/ || $7 != expected_bytes) bad = 1
    if ($8 != "yes") bad = 1
    seen[key]++
    reps[key SUBSEP $3]++
    rows++
}
END {
    if (rows != 30 || NR != 31) bad = 1
    for (key in expected) {
        if (seen[key] != 3) bad = 1
        for (rep = 1; rep <= 3; rep++)
            if (reps[key SUBSEP rep] != 1) bad = 1
    }
    if (bad) {
        print "E4 validation failed: expected 30 valid measurements (3 per configuration)." > "/dev/stderr"
        exit 1
    }
}' "$CSV"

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
        printf "%s,%s,%d,%.9f,%.9f,%.9f,%.0f\n", fields[1], fields[2], n[key], \
            real[key]/n[key], user[key]/n[key], sys[key]/n[key], bytes[key]/n[key]
    }
}' "$CSV" > "$MEANS_UNSORTED"

{
    head -n 1 "$MEANS_UNSORTED"
    tail -n +2 "$MEANS_UNSORTED" | sort -t, -k1,1 -k2,2n
} > "$MEANS"

if [ "$(wc -l < "$MEANS")" -ne 11 ]; then
    echo "E4 validation failed: expected 10 mean rows." >&2
    exit 1
fi

echo "E4 raw data: $CSV"
echo "E4 means: $MEANS"
echo "Environment: $ENV"
echo
echo "===== E4 RAW MEASUREMENTS ====="
cat "$CSV"
echo
echo "===== E4 MEAN MEASUREMENTS ====="
cat "$MEANS"
echo
echo "===== E4 ENVIRONMENT ====="
cat "$ENV"
