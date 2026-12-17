# E4 I/O Copy Experiment

## Run

From the repository root:

```bash
bash experiments/run_e4.sh
```

An optional output directory can be supplied:

```bash
bash experiments/run_e4.sh /tmp/e4-results
```

The script creates a deterministic 20 MiB source file, compiles the benchmark driver with warnings treated as errors, and runs 30 measurements:

- `read/write` one byte at a time: 3 repetitions.
- `fgetc/fputc`: 3 repetitions.
- Buffered `read/write`: 128 B, 1 KiB, 8 KiB, and 64 KiB; 3 repetitions each.
- `fread/fwrite`: 128 B, 1 KiB, 8 KiB, and 64 KiB; 3 repetitions each.

The runner validates every result, requires exactly 30 successful rows (three per configuration), checks that every output is exactly 20 MiB, and verifies the copied content before it generates means.

## Output files

- `e4-raw.csv`: one row per run, including real/user/system time, bytes written, and verification status.
- `e4-means.csv`: mean timing for each method and buffer configuration, in deterministic order.
- `e4-environment.txt`: date, OS, CPU, filesystem, source size, timing scope, and cache policy.

## Timing, cache policy, and verification

The driver reports timings measured inside `bench_copy()`: real time uses `CLOCK_MONOTONIC`; user and system CPU times use `getrusage(RUSAGE_SELF)`. The timer includes the selected copy method's source/destination open, transfer, and close operations. Byte-for-byte verification occurs after the timed section.

Before each measured run, the runner reads the source file once to prime the page cache. Therefore, the experiment compares **warm-cache copy latency**. It does not measure cold-start disk reads or durable-write latency: no `fsync()` is included. These limits must be stated when interpreting the results.

The benchmark function verifies the destination after timing, and the runner performs a second byte-for-byte verification. The raw CSV is generated only from actual run output. Do not add estimated or manually invented measurements. If a run fails or any expected configuration is missing, the script stops without presenting a valid means file.

## Report use

Use the generated raw and mean CSV files as the only source for numerical results, charts, and hypothesis evaluation. Record the machine and filesystem details from the environment file. Distinguish warm-cache latency from durable storage performance. No performance conclusion should be written before the experiment has run successfully and its evidence has been reviewed.
