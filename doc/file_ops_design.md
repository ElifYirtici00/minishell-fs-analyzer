# File Operations and I/O Benchmark Module Design (`file_ops`)

## 1. Public Interface

Declared in [`include/file_ops.h`](../include/file_ops.h) and implemented in [`src/file_ops.c`](../src/file_ops.c):

### Mini-Shell Integration Entry Point
- `int file_operations_run(int argc, char **argv);`
  - **Return values:**
    - `0`: Command recognized and executed successfully.
    - `-1`: Command recognized, but failed due to invalid arguments, validation error, or POSIX/stdio error.
    - `1`: Command name (`argv[0]`) is not part of this module (allows the shell dispatcher to fall through to other built-ins or `execvp()`).

### Supported Commands
| Command | Syntax | POSIX / C API |
|---|---|---|
| `mylink` | `mylink <source> <target>` | `link(2)` |
| `mysymlink` | `mysymlink <target> <link_name>` | `symlink(2)` |
| `myreadlink` | `myreadlink <link_name>` | `readlink(2)` |
| `mychmod` | `mychmod <octal_mode> <file>` | `chmod(2)` |
| `myumask` | `myumask <octal_mask>` | `umask(2)` |
| `myunlink` | `myunlink <file>` | `open(2)`, `unlink(2)`, `lstat(2)`, `read(2)`, `close(2)` |
| `mycat_bench` | `mycat_bench <source> <target>` | `open(2)`, `read(2)`, `write(2)`, `fgetc(3)`, `fputc(3)`, `fread(3)`, `fwrite(3)` |

### Benchmark Helper API
- `int bench_copy(const char *src, const char *dst, copy_method_t method, size_t buf_size, bench_result_t *result);`
- `int bench_run_all(const char *src, const char *target_prefix);`
- `int bench_create_src(const char *path, size_t size);`
- `int bench_verify(const char *src, const char *dst);`

---

## 2. Validation Rules

1. **Octal Mode & Mask Parsing (`mychmod`, `myumask`)**:
   - Rejects empty strings, `+`/`-` signs, whitespace, non-octal characters (outside `'0'`–`'7'`), trailing characters, and `strtoul()` `ERANGE` overflow.
   - `mychmod` allows modes in `[0000, 07777]` (standard permission bits plus setuid/setgid/sticky).
   - `myumask` requires exactly one argument (`myumask <octal_mask>`) and restricts the mask to `[0000, 00777]`. Extra or missing arguments are rejected with `-1`.
2. **Benchmark Arguments and Source File (`mycat_bench`)**:
   - Requires `argc == 3` (`mycat_bench <source> <target>`).
   - Verifies via `stat()` that `<source>` exists, is a regular file (`S_ISREG`), and has size `>= 20 MiB` (`BENCH_MIN_SRC_SZ = 20 * 1024 * 1024`).

---

## 3. Error Handling & Resource Management

- **Truncated `readlink()` Detection (`cmd_myreadlink`)**:
  - Starts with a `4096`-byte dynamically allocated buffer. If `readlink()` returns `n == bufsiz` (indicating possible truncation), the buffer is doubled up to `READLINK_MAX_BUF` (`1 MiB`) and retried. If it still fills the maximum buffer, an explicit truncation error is reported and `-1` is returned. Memory is freed on all exit paths.
- **Post-Unlink Verification (`cmd_myunlink`)**:
  - Opens `<file>` before `unlink()`, verifies directory entry removal via `lstat(path) == -1 && errno == ENOENT`, reads from the open descriptor to confirm inode persistence, and propagates any `read()` or `close()` failure as `-1`.
- **Stdio & Syscall Error Propagation**:
  - `copy_byte_sc` and `copy_buf_sc` handle short writes in a loop, check `read()` / `write()` / `close()` return values, and never call `close(-1)`.
  - `copy_char_std` (using `int c` for `fgetc()`) and `copy_block_std` check `ferror()`, `fflush()`, and `fclose()` return values and return `-1` on any failure.
- **Timing Checks**:
  - `clock_gettime(CLOCK_MONOTONIC, ...)` and `getrusage(RUSAGE_SELF, ...)` return values are checked and failures are propagated as `-1`.

---

## 4. Benchmark Safety

- **Source / Destination Collision Prevention**:
  - Before opening or truncating any destination file (`O_TRUNC` or `"wb"`), `check_src_dst_collision()` compares `stat(src)` and `stat(dst)` `(st_dev, st_ino)` pairs.
  - Because `stat()` follows symbolic links and hard links share the same inode, same-path, hard-link alias, and symbolic-link alias collisions are all detected and rejected before any data is overwritten or truncated.
- **Separate Target Files & Recreation**:
  - `bench_run_all()` writes each method/buffer combination to a distinct target path derived from `<target>` (e.g., `<target>_byte_sc`, `<target>_buf_sc_128B`, ..., `<target>_blk_std_64KiB`) and recreates each target before every repetition.
  - Every copy is verified byte-for-byte against `<source>` via `bench_verify()`.

---

## 5. Integration Responsibilities

- **`src/main.c`**: Kept clean as the shared entry point for the integrated mini-shell.
- **Parent-Process Execution (`myumask`)**:
  - The mini-shell must invoke `file_operations_run()` directly in the parent process (before any `fork()`) so that `myumask` updates the shell's own process `umask` and persists for subsequent file creations and child processes.
- **Standalone Test Driver (`tests/file_ops_driver.c`)**:
  - Provides both a CLI mode (`./file_ops_driver <cmd> [args...]`) and an interactive loop (`./file_ops_driver`) for independent module testing without modifying `src/main.c`.
