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

## Output files

- `e4-raw.csv`: one row per run, including real/user/system time, bytes written, and verification status.
- `e4-means.csv`: mean timing for each method and buffer configuration.
- `e4-environment.txt`: date, OS, CPU, filesystem, source size, and timing scope.

## Timing and verification

The driver reports the timings measured inside `bench_copy()`: real time uses `CLOCK_MONOTONIC`; user and system CPU times use `getrusage(RUSAGE_SELF)`. The timer stops after the copy method closes the destination and before byte-for-byte verification. The benchmark function then verifies the output, and the runner performs a second verification after the command returns.

The raw CSV is generated only from actual run output. Do not add estimated or manually invented measurements. If a run fails, the script stops and reports the failing configuration.

## Report use

Use the generated raw and mean CSV files as the only source for numerical results, charts, and hypothesis evaluation. Record the machine and filesystem details from the environment file. No performance conclusion should be written before the experiment has been run on the target Linux environment.
