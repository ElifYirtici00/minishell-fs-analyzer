# File Operations and I/O Benchmark

## File and link operations

The file-operations module exposes the following commands through
`file_operations_run()`:

| Command | Purpose | Main system interface |
|---|---|---|
| `mylink <source> <target>` | Create a hard link | `link()` |
| `mysymlink <target> <link_name>` | Create a symbolic link | `symlink()` |
| `myreadlink <link_name>` | Display a symbolic link's stored target | `readlink()` |
| `mychmod <octal_mode> <file>` | Change file permissions | `chmod()` |
| `myumask <octal_mask>` | Change the process file-creation mask | `umask()` |
| `myunlink <file>` | Remove a directory entry and demonstrate open-descriptor behavior | `open()`, `unlink()`, `read()`, `close()` |
| `mycat_bench <source> <target>` | Run the I/O copy benchmark | Project benchmark functions |

The commands validate their argument counts and report system-call failures
through standard error. Octal modes and masks are parsed strictly: only
octal digits are accepted and values outside the supported range are rejected.

The shell integration must execute `myumask` in the parent process. The
implementation changes the calling process's mask directly; running it only
in a child would prevent the new mask from affecting later commands in the
shell.

### Open descriptor behavior after unlink

`myunlink` first opens the file, removes its directory entry with
`unlink()`, checks that the path is no longer present, and then reads one
byte through the descriptor that was opened earlier. This demonstrates the
POSIX distinction between a pathname and an open file description: removing
the final directory entry does not invalidate an already-open descriptor.
The underlying file data remains accessible through that descriptor until it
is closed and the final link/reference is gone.

## Benchmark methods

The benchmark compares four implementations:

1. **Byte-level system calls:** one-byte `read()` and `write()` operations.
2. **Buffered system calls:** `read()` and `write()` using an allocated
   user-space buffer.
3. **Character stdio:** `fgetc()` and `fputc()`.
4. **Block stdio:** `fread()` and `fwrite()` using an allocated buffer.

The buffered methods are evaluated with 128 B, 1 KiB, 8 KiB, and 64 KiB
buffers. The byte-level and character-level methods do not expose a
configurable transfer-buffer size. The benchmark uses a minimum source size
of 20 MiB and performs three repetitions for each method/configuration.

## Experimental procedure and timing

Run the reproducible experiment from the repository root:

```bash
bash experiments/run_e4.sh
```

The runner creates a deterministic 20 MiB input, compiles the standalone
driver with `-Wall -Wextra -Wpedantic -Werror`, and executes 30 copy runs:
three repetitions for each of the two unbuffered configurations, plus three
repetitions for each of the eight buffered configurations.

Real time is measured with `CLOCK_MONOTONIC`. User and system CPU times are
measured with `getrusage(RUSAGE_SELF)`. The timer covers the selected copy
method and ends after the destination is closed. Byte-for-byte verification
is performed after the timed section by the benchmark function; the runner
then performs a second verification. This keeps verification work outside
the reported copy-time interval.

The runner writes:
- `experiments/e4-results/e4-raw.csv`: individual run measurements;
- `experiments/e4-results/e4-means.csv`: mean timings per method/configuration;
- `experiments/e4-results/e4-environment.txt`: date, OS, CPU, filesystem,
  source size, and timing details.

## Results and discussion

**Measurement status:** pending execution on the project Linux environment.
No timing values are included in this draft because the E4 runner has not yet
been executed here. Populate the following table directly from
`e4-means.csv` after a successful run.

| Method | Buffer | Mean real (s) | Mean user (s) | Mean system (s) |
|---|---:|---:|---:|---:|
| Byte-level read/write | N/A | Pending | Pending | Pending |
| Character stdio | N/A | Pending | Pending | Pending |
| Buffered read/write | 128 B | Pending | Pending | Pending |
| Buffered read/write | 1 KiB | Pending | Pending | Pending |
| Buffered read/write | 8 KiB | Pending | Pending | Pending |
| Buffered read/write | 64 KiB | Pending | Pending | Pending |
| Block stdio | 128 B | Pending | Pending | Pending |
| Block stdio | 1 KiB | Pending | Pending | Pending |
| Block stdio | 8 KiB | Pending | Pending | Pending |
| Block stdio | 64 KiB | Pending | Pending | Pending |

The raw CSV must show three successful repetitions for every configuration,
with each output marked as verified and containing the expected 20 MiB.
Record the environment from `e4-environment.txt` alongside the results.

### Research questions and hypotheses

- **RQ4:** Compare the observed copy time and CPU usage of the four I/O
  strategies and the tested buffer sizes.
- **H1:** Evaluate whether buffered I/O reduces overhead compared with
  one-byte-at-a-time operations. Accept or reject only after comparing the
  measured results.
- **H2:** Evaluate how buffer size affects buffered system-call and stdio
  performance. State the observed trend from the measurements rather than
  assuming that the largest buffer is always fastest.

### Limitations

Results are dependent on the CPU, operating system, filesystem, cache state,
and system load recorded for the experiment. Three repetitions provide a
small sample, so small timing differences should not be treated as decisive.
No conclusion about RQ4, H1, or H2 should be finalized until the raw data has
been generated and reviewed.
