# File Operations and I/O Benchmark Module Design

## Scope

This module provides six POSIX file/link built-ins and a repeatable copy benchmark. The public shell-facing entry point is `file_operations_run(int argc, char **argv)` in `include/file_ops.h`; implementation belongs in `src/file_ops.c`.

## File and link commands

| Command | Interface | POSIX operation | Expected behavior |
|---|---|---|---|
| `mylink` | `mylink <source> <target>` | `link()` | Create a hard link; fail without overwriting an existing target. |
| `mysymlink` | `mysymlink <target> <link_name>` | `symlink()` | Create a symbolic link; the target may be absent. |
| `myreadlink` | `myreadlink <link_name>` | `readlink()` | Print the stored link target; grow the buffer if the result may be truncated. |
| `mychmod` | `mychmod <octal_mode> <file>` | `chmod()` | Validate octal digits and range before changing permissions. |
| `myumask` | `myumask <octal_mask>` | `umask()` | Change the calling process mask; dispatch in the shell parent, not a child. |
| `myunlink` | `myunlink <file>` | `open()`, `unlink()`, `read()`, `close()` | Demonstrate that an already-open descriptor remains usable after removing the directory entry. |

All commands validate argument counts, report system errors, return a failure status on invalid input or failed system calls, and release acquired resources on every exit path. Preserve the original operation error when reporting a secondary cleanup failure.

## Open descriptor after unlink test

1. Create a regular file containing a known byte sequence.
2. Open it with `open(path, O_RDONLY)`.
3. Call `unlink(path)` and verify the path no longer resolves.
4. Read through the still-open descriptor and compare the bytes with the original sequence.
5. Close the descriptor and check the close result.

The test must not infer continued access from file existence: the directory entry is gone while the open file description remains valid until its references are closed.

## Copy benchmark

The benchmark compares four independent implementations:

1. Byte-level system calls: `read(fd, &byte, 1)` and `write(fd, &byte, 1)`.
2. Buffered system calls: `read()` and `write()` with a configurable memory buffer.
3. Character stdio: `fgetc()` and `fputc()`.
4. Block stdio: `fread()` and `fwrite()` with a configurable memory buffer.

Use a source file of at least 20 MiB. Required buffer sizes for buffered methods are 128 B, 1 KiB, 8 KiB, and 64 KiB. Give every method/configuration its own destination and recreate that destination before each repetition. Run at least three repetitions per configuration.

## Correctness and failure handling

- Loop on partial reads and writes; distinguish EOF from errors.
- Treat zero-byte writes before completion as failure.
- Check stdio read/write errors and check `fflush()`/close operations before reporting success.
- Check allocation, open, and timing calls; clean up all descriptors, streams, and buffers.
- Prevent source/destination aliasing (same path, hard link, or symlink to the same inode) before truncating a destination.
- Verify output size and byte-for-byte content after each run. A verification mismatch is a failed benchmark run, not a successful measurement.

## Measurement and reporting

Record elapsed real time plus process user and system CPU time for every repetition. Retain raw measurements, compute arithmetic means per configuration, and report the operating system, CPU, filesystem, source size, buffer size, timing tool, and whether flush/close is included. Compare observed results to RQ4, H1, and H2 using only measured evidence; discuss run-to-run variation and limitations.

## Mini-shell integration contract

The shell calls `file_operations_run()` with the parsed argument vector. The call executes in the parent process for `myumask`, so its change persists for subsequent commands. Other module commands can also run as built-ins if their output/error redirection is applied and restored safely by the shell. The module must not duplicate shell parsing or process management.
