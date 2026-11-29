/*
 * file_ops.h – File and Link Operations + I/O Buffering Benchmark
 *
 * Section 4.5 – File and Link Operations
 * Section 4.6 – I/O Buffering Benchmark Tool
 *
 * All six mandatory commands:
 *   mylink, mysymlink, myreadlink, mychmod, myumask, myunlink
 *
 * Four mandatory copy methods:
 *   1. Byte-level  : read() / write()   (no user-space buffer)
 *   2. Buffered SC : read() / write()   (user-space buffer, variable size)
 *   3. Char stdio  : fgetc() / fputc()
 *   4. Block stdio : fread() / fwrite()  (variable block size)
 *
 * Buffer sizes tested: 128 B, 1 KiB, 8 KiB, 64 KiB
 * Source file size   : at least 20 MiB
 * Repetitions        : 3 (for real/user/sys time averaging)
 */

#ifndef FILE_OPS_H
#define FILE_OPS_H

#include <sys/types.h>
#include <sys/stat.h>

/* ───────────────────────────────────────────────
 * Section 4.5 – File and Link Operations
 * ─────────────────────────────────────────────── */

/*
 * mylink <existing> <new>
 *   POSIX: link(2)
 *   Creates a hard link named <new> pointing to <existing>.
 *   Returns 0 on success, -1 on error (errno set).
 */
int cmd_mylink(int argc, char *argv[]);

/*
 * mysymlink <target> <linkname>
 *   POSIX: symlink(2)
 *   Creates a symbolic link <linkname> -> <target>.
 *   Returns 0 on success, -1 on error.
 */
int cmd_mysymlink(int argc, char *argv[]);

/*
 * myreadlink <linkname>
 *   POSIX: readlink(2)
 *   Reads and prints the target of the symbolic link <linkname>.
 *   Returns 0 on success, -1 on error.
 */
int cmd_myreadlink(int argc, char *argv[]);

/*
 * mychmod <octal_mode> <file>
 *   POSIX: chmod(2)
 *   Changes the permission bits of <file> to the given octal mode.
 *   Returns 0 on success, -1 on error.
 */
int cmd_mychmod(int argc, char *argv[]);

/*
 * myumask [octal_mask]
 *   POSIX: umask(2)
 *   With no argument: prints the current process umask (octal).
 *   With argument   : sets the process umask to the given octal value.
 *   Returns 0 always.
 */
int cmd_myumask(int argc, char *argv[]);

/*
 * myunlink <file>
 *   POSIX: unlink(2)
 *   Removes the directory entry for <file>.
 *   Demo test: opens the file first with open(2), calls unlink(2),
 *   then verifies the file descriptor is still readable (continued
 *   access through an open fd after unlink).
 *   Returns 0 on success, -1 on error.
 */
int cmd_myunlink(int argc, char *argv[]);

/* ───────────────────────────────────────────────
 * Section 4.6 – I/O Buffering Benchmark Tool
 * ─────────────────────────────────────────────── */

/* Supported buffer/block sizes (bytes) */
#define BENCH_BUF_128     128
#define BENCH_BUF_1K      1024
#define BENCH_BUF_8K      (8 * 1024)
#define BENCH_BUF_64K     (64 * 1024)

/* Minimum source file size for benchmark (20 MiB) */
#define BENCH_MIN_SRC_SZ  (20 * 1024 * 1024)

/* Number of repetitions for each measurement */
#define BENCH_REPS        3

/*
 * Copy method identifiers
 *   COPY_BYTE_SC  – read()/write() one byte at a time (syscall per byte)
 *   COPY_BUF_SC   – read()/write() with a user-space buffer (variable size)
 *   COPY_CHAR_STD – fgetc()/fputc()  (char-level stdio buffering)
 *   COPY_BLOCK_STD – fread()/fwrite() (block-level stdio buffering)
 */
typedef enum {
    COPY_BYTE_SC   = 0,
    COPY_BUF_SC    = 1,
    COPY_CHAR_STD  = 2,
    COPY_BLOCK_STD = 3
} copy_method_t;

/*
 * bench_result_t – timing and verification data for one run
 *   real_sec  – wall-clock elapsed time (clock_gettime CLOCK_MONOTONIC)
 *   user_sec  – user CPU time  (getrusage)
 *   sys_sec   – kernel CPU time (getrusage)
 *   bytes_out – bytes written to destination (for content verification)
 *   ok        – 1 if destination matches source byte-for-byte
 */
typedef struct {
    double real_sec;
    double user_sec;
    double sys_sec;
    long   bytes_out;
    int    ok;
} bench_result_t;

/*
 * bench_copy()
 *   Copies <src> to <dst> using the specified <method> and <buf_size>.
 *   <dst> is (re)created before every call; caller must remove it afterwards.
 *   Populates *result.
 *   Returns 0 on success, -1 on error (errno set).
 *
 *   Error handling contract:
 *     – Short reads  : loop until full buffer or EOF.
 *     – Short writes : loop until all bytes written; abort on error.
 *     – stdio errors : checked with ferror() after each operation.
 *     – Resources    : all fds/FILE* closed in every exit path.
 */
int bench_copy(const char *src, const char *dst,
               copy_method_t method, size_t buf_size,
               bench_result_t *result);

/*
 * bench_run_all()
 *   Runs the full benchmark matrix:
 *     – All four copy methods
 *     – Buffer sizes: 128 B, 1 KiB, 8 KiB, 64 KiB
 *       (byte-SC uses buf_size=1 always; char-stdio ignores buf_size)
 *     – BENCH_REPS repetitions, averages real/user/sys times
 *   Prints a formatted table to stdout.
 *   Experiment E4: compares method performance across buffer sizes.
 *   Hypotheses RQ4, H1, H2:
 *     RQ4 – Does buffering reduce system-call overhead?
 *     H1  – Buffered methods outperform byte-level read/write.
 *     H2  – Block stdio (fread/fwrite) ≈ buffered syscall at equal buf_size.
 *
 *   <src> must be a regular file of at least BENCH_MIN_SRC_SZ bytes.
 *   Returns 0 on success, -1 on error.
 */
int bench_run_all(const char *src);

/*
 * bench_create_src()
 *   Creates (or overwrites) a source file of exactly <size> bytes filled
 *   with pseudo-random data.  Used to prepare benchmark test data.
 *   Returns 0 on success, -1 on error.
 */
int bench_create_src(const char *path, size_t size);

/*
 * bench_verify()
 *   Compares <src> and <dst> byte-for-byte.
 *   Returns 1 if identical, 0 if different, -1 on I/O error.
 */
int bench_verify(const char *src, const char *dst);

/*
 * cmd_mybench – mini-shell command entry point
 *   Usage: mybench <src_file>
 *   If <src_file> does not exist or is smaller than BENCH_MIN_SRC_SZ,
 *   it is created/extended with bench_create_src().
 *   Then runs bench_run_all(<src_file>).
 */
int cmd_mybench(int argc, char *argv[]);

#endif /* FILE_OPS_H */
