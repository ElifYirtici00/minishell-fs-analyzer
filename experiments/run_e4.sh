#!/usr/bin/env bash
# Reproducible E4 runner. Requires the file-operations module from PR #15.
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
    echo "Timing: /usr/bin/time; real=wall-clock, user=process user CPU, sys=process system CPU"
    echo "Timing scope: bench_copy copy phase only; starts immediately before the copy method and stops after output close"
    echo "Verification: bench_copy performs byte-for-byte verification after the timer stops; the runner repeats verification after the timed invocation"
    echo "Note: /usr/bin/time also records process-level real/user/sys totals; these include driver startup and are retained as external timing data"
} > "$ENV"

echo "method,buffer_bytes,repetition,real_s,user_s,sys_s,verified" > "$CSV"

run_case() {
    local method="$1" label="$2" buffer="$3" repetition="$4"
    local target="$TMP/out-${method}-${buffer}-${repetition}"
    local timing rc real user sys
    set +e
    timing=$(/usr/bin/time -f '%e,%U,%S' -o "$TMP/time.txt" \
        "$DRIVER" --bench-copy "$SRC" "$target" "$method" "$buffer" 2>"$TMP/run.err")
    rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        cat "$TMP/run.err" >&2
        echo "Benchmark failed: $label buffer=$buffer repetition=$repetition" >&2
        return 1
    fi
    if ! "$DRIVER" --verify "$SRC" "$target" >/dev/null; then
        echo "Verification failed: $label buffer=$buffer repetition=$repetition" >&2
        return 1
    fi
    IFS=, read -r real user sys < "$TMP/time.txt"
    printf '%s,%s,%s,%s,%s,%s,yes\n' "$label" "$buffer" "$repetition" "$real" "$user" "$sys" >> "$CSV"
}

# Method 0 and 2 have no user-selected transfer buffer; use one run configuration.
for repetition in 1 2 3; do
    run_case 0 byte-read-write 1 "$repetition"
    run_case 2 fgetc-fputc 1 "$repetition"
done

# Methods 1 and 3 are measured at each required buffer size.
for method in 1 3; do
    if [ "$method" -eq 1 ]; then label=buffered-read-write; else label=fread-fwrite; fi
    for buffer in 128 1024 8192 65536; do
        for repetition in 1 2 3; do
            run_case "$method" "$label" "$buffer" "$repetition"
        done
    done
done

awk -F, 'BEGIN { OFS=","; print "method","buffer_bytes","runs","mean_real_s","mean_user_s","mean_sys_s" }
NR>1 { key=$1 OFS $2; n[key]++; r[key]+=$4; u[key]+=$5; s[key]+=$6 }
END { for (key in n) { split(key,a,OFS); printf "%s,%s,%d,%.6f,%.6f,%.6f\n",a[1],a[2],n[key],r[key]/n[key],u[key]/n[key],s[key]/n[key] } }' "$CSV" > "$MEANS"

echo "E4 raw data: $CSV"
echo "E4 means: $MEANS"
echo "Environment: $ENV"
