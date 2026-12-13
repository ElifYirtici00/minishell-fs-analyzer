/*
 * file_ops.h - File and Link Operations + I/O Buffering Benchmark
 *
 * Section 4.5 - File and Link Operations
 * Section 4.6 - I/O Buffering Benchmark Tool
 *
 * Public integration entry point:
 *   int file_operations_run(int argc, char **argv);
 *
 * Mandatory commands:
 *   mylink <source> <target>
 *   mysymlink <target> <link_name>
 *   myreadlink <link_name>
 *   mychmod <mode> <file>
 *   myumask <mask>
 *   myunlink <file>
 *   mycat_bench <source> <target>
 *
 * Parent-process compatibility:
 *   Commands dispatched via file_operations_run() execute in the calling
 *   process without forking. In particular, myumask modifies the calling
 *   process's file mode creation mask directly, so the mini-shell must
 *   invoke file_operations_run() in the parent process (as a built-in).
 */

#ifndef FILE_OPS_H
#define FILE_OPS_H

#include <stddef.h>
#include <sys/stat.h>
#include <sys/types.h>

/* ---------------------------------------------------------------------------
 * Mini-Shell Integration Entry Point
 * --------------------------------------------------------------------------- */

/*
 * file_operations_run()
 *   Dispatches a parsed command (argv[0]..argv[argc-1]) belonging to the
 *   File Operations or Benchmark module.
 *
 *   Returns:
 *     0  on command success
 *    -1  on invalid arguments, validation error, or system/library failure
 *     1  if argv[0] is not a recognized command in this module
 */
int file_operations_run(int argc, char **argv);

/* ---------------------------------------------------------------------------
 * Section 4.5 - File and Link Operations
 * --------------------------------------------------------------------------- */

int cmd_mylink(int argc, char *argv[]);
int cmd_mysymlink(int argc, char *argv[]);
int cmd_myreadlink(int argc, char *argv[]);
int cmd_mychmod(int argc, char *argv[]);
int cmd_myumask(int argc, char *argv[]);
int cmd_myunlink(int argc, char *argv[]);

/* ---------------------------------------------------------------------------
 * Section 4.6 - I/O Buffering Benchmark Tool
 * --------------------------------------------------------------------------- */

/* Supported buffer/block sizes (bytes) */
#define BENCH_BUF_128     128
#define BENCH_BUF_1K      1024
#define BENCH_BUF_8K      (8 * 1024)
#define BENCH_BUF_64K     (64 * 1024)

/* Minimum source file size for benchmark (20 MiB) */
#define BENCH_MIN_SRC_SZ  (20UL * 1024UL * 1024UL)

/* Number of repetitions for each measurement */
#define BENCH_REPS        3

typedef enum {
    COPY_BYTE_SC   = 0, /* Method A: read(fd, &c, 1) / write(fd, &c, 1) */
    COPY_BUF_SC    = 1, /* Method B: read() / write() with buffer */
    COPY_CHAR_STD  = 2, /* Method C: fgetc() / fputc() (int variable) */
    COPY_BLOCK_STD = 3  /* Method D: fread() / fwrite() with buffer */
} copy_method_t;

typedef struct {
    double real_sec;
    double user_sec;
    double sys_sec;
    long   bytes_out;
    int    ok;
} bench_result_t;

/*
 * bench_copy()
 *   Copies <src> to <dst> using <method> and <buf_size>.
 *   Rejects source/destination collisions (same inode/device via stat(),
 *   including hard links and symbolic links) before opening/truncating <dst>.
 *   Returns 0 on success, -1 on error.
 */
int bench_copy(const char *src, const char *dst,
               copy_method_t method, size_t buf_size,
               bench_result_t *result);

/*
 * bench_run_all()
 *   Runs all four copy methods across required buffer sizes (128 B, 1 KiB,
 *   8 KiB, 64 KiB) with BENCH_REPS repetitions each, writing to separate target
 *   files derived from <target_prefix> and recreating targets before each run.
 *   Returns 0 on success, -1 on error.
 */
int bench_run_all(const char *src, const char *target_prefix);

/*
 * bench_create_src()
 *   Helper for test/experiment setup: creates a file of <size> bytes filled
 *   with deterministic pseudo-random data.
 *   Returns 0 on success, -1 on error.
 */
int bench_create_src(const char *path, size_t size);

/*
 * bench_verify()
 *   Verifies that <src> and <dst> have identical size and byte-for-byte content.
 *   Returns 1 if identical, 0 if different, -1 on I/O error.
 */
int bench_verify(const char *src, const char *dst);

/*
 * cmd_mycat_bench()
 *   Usage: mycat_bench <source> <target>
 *   Validates that <source> exists, is a regular file, and is >= 20 MiB,
 *   prevents source/target collisions, and executes bench_run_all().
 */
int cmd_mycat_bench(int argc, char *argv[]);

#endif /* FILE_OPS_H */
