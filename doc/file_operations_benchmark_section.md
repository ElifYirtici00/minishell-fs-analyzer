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
configurable transfer-buffer size. The benchmark uses a 20 MiB source and
performs three repetitions for each method/configuration (30 runs total).

## Experimental procedure and timing

Run the reproducible experiment from the repository root:

```bash
bash experiments/run_e4.sh
```

The runner creates deterministic input and compiles the standalone driver
with `-Wall -Wextra -Wpedantic -Werror`. It validates that all 30 measurements
are present, each configuration has exactly three repetitions, each output
contains 20 MiB, all timing fields are numeric, and every copy passes
byte-for-byte verification. Means are produced only after these checks pass.

Real time is measured with `CLOCK_MONOTONIC`. User and system CPU times are
measured with `getrusage(RUSAGE_SELF)`. Before timing starts, `bench_copy()`
prepares the destination by creating or truncating it and closing that
preparation descriptor. The selected copy method then opens/truncates the
destination again inside the timed interval. The timer covers the method's
source/destination open, transfer, and close. For the `fgetc/fputc` and
`fread/fwrite` methods, the explicit destination `fflush()` and
`fclose()` are also timed. Byte-for-byte verification is performed after
the timed section by the benchmark function; the runner then performs a
second verification.

**Cache policy and interpretation:** the runner reads the source file once
before each measured run to prime the page cache. The reported values
therefore represent warm-cache copy latency. No `fsync()` is included, so
the experiment does not measure durable-write latency or cold-cache disk
performance.

## Results and discussion

**Measurement result:** E4 run #4 completed successfully on 2026-12-17.
It produced 30 successful raw measurements and 10 mean rows; every output
was exactly 20,971,520 bytes and passed byte-for-byte verification. The
raw data, means, and environment are committed under
`experiments/e4-results/`.

- [GitHub Actions run #4 — successful E4 measurement](https://github.com/ElifYirtici00/minishell-fs-analyzer/actions/runs/50087678751)
- [Download the E4 evidence artifact](https://github.com/ElifYirtici00/minishell-fs-analyzer/actions/runs/50087678751/artifacts/17130959634)

### Environment

| Property | Recorded value |
|---|---|
| Date | 2026-12-17 |
| Operating system | Ubuntu 26.04.1 LTS (GitHub-hosted runner) |
| Kernel | Linux 7.0.0-1018-aws, x86_64 |
| Compiler | GCC 15.2.0 |
| CPU | Intel Xeon 6975P-C |
| Available vCPUs | 4 |
| Filesystem | ext4 |
| Input size | 20 MiB (20,971,520 bytes) |
| Repetitions | 3 per configuration |

### Mean measurements

All times are in seconds. Each row is the arithmetic mean of three runs.

| Method | Buffer | Mean real | Mean user | Mean system |
|---|---:|---:|---:|---:|
| Byte-level read/write | N/A | 10.444208120 | 1.987628667 | 8.454501667 |
| Character stdio | N/A | 0.067858154 | 0.053159333 | 0.012909667 |
| Buffered read/write | 128 B | 0.095685415 | 0.015774333 | 0.078854667 |
| Buffered read/write | 1 KiB | 0.026365233 | 0.001824333 | 0.021560000 |
| Buffered read/write | 8 KiB | 0.015027220 | 0.000000000 | 0.013471000 |
| Buffered read/write | 64 KiB | 0.013078510 | 0.000000000 | 0.010986000 |
| Block stdio | 128 B | 0.019482006 | 0.002055000 | 0.016596667 |
| Block stdio | 1 KiB | 0.017793033 | 0.002177000 | 0.013784667 |
| Block stdio | 8 KiB | 0.016854670 | 0.000680000 | 0.014600667 |
| Block stdio | 64 KiB | 0.014270003 | 0.000000000 | 0.012631667 |

### Real-time comparison

The byte-level system-call method is substantially slower than the other
approaches. The best measured configuration was buffered `read/write` with
a 64 KiB buffer at approximately 13.08 ms per 20 MiB copy. The byte-level
method required approximately 10.44 s, or about **799 times longer** in this
environment.

```mermaid
xychart-beta
    x-axis ["byte-RW", "fgetc", "rw-128B", "rw-1K", "rw-8K", "rw-64K", "stdio-128B", "stdio-1K", "stdio-8K", "stdio-64K"]
    y-axis "Mean real time (s)" 0 --> 11
    bar [10.444208, 0.067858, 0.095685, 0.026365, 0.015027, 0.013079, 0.019482, 0.017793, 0.016855, 0.014270]
```

For a clearer comparison among the faster methods (excluding byte-level
system calls):

```mermaid
xychart-beta
    x-axis ["fgetc", "rw-128B", "rw-1K", "rw-8K", "rw-64K", "stdio-128B", "stdio-1K", "stdio-8K", "stdio-64K"]
    y-axis "Mean real time (s)" 0 --> 0.10
    bar [0.067858, 0.095685, 0.026365, 0.015027, 0.013079, 0.019482, 0.017793, 0.016855, 0.014270]
```

### Research questions and hypotheses

- **RQ4 — How do the I/O strategies and buffer sizes compare?** The
  measurements show a large cost for issuing one-byte system calls. Buffered
  system calls and stdio methods complete the same 20 MiB copy much faster.
  Among the tested configurations, 64 KiB buffered `read/write` is fastest
  by mean real time, followed by 64 KiB `fread/fwrite`.

- **H1 — Buffered I/O reduces overhead compared with one-byte-at-a-time
  operations.** **Supported by this experiment.** The 64 KiB buffered
  `read/write` configuration is about 799 times faster than byte-level
  `read/write` by mean real time. Character stdio and block stdio also
  outperform the byte-level system-call method substantially.

- **H2 — Increasing buffer size improves performance.** **Partially
  supported; the result depends on the interface and repeatability.** In
  run #4, buffered `read/write` improves steadily from 128 B (95.69 ms) to
  64 KiB (13.08 ms), and `fread/fwrite` also improves from 128 B (19.48 ms)
  to 64 KiB (14.27 ms). However, an independent successful E4 run #2 found
  the 1 KiB `fread/fwrite` configuration faster than 64 KiB. With only
  three repetitions per run and some variation between hosted runners, the
  data does not establish a universal monotonic buffer-size rule.

### Limitations

These results describe a GitHub-hosted virtual machine, one filesystem,
one 20 MiB input, and three repetitions per configuration. The source is
warmed before each run, so the figures describe warm-cache copy latency;
they must not be presented as cold-cache or durable storage throughput.
No `fsync()` is timed. The fixed measurement order, virtualized CPU, system
load, cache behavior, and small repetition count may influence small
differences. The separate successful run #2 produced a different best
`fread/fwrite` buffer size, reinforcing that conclusion. The result is
useful for comparing these implementations under the recorded conditions,
but it is not a universal ranking for every machine or storage device.
