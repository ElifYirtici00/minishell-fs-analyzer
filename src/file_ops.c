/*
 * file_ops.c – Implementation of file/link operations and I/O benchmark
 *
 * Section 4.5 – File and Link Operations
 * Section 4.6 – I/O Buffering Benchmark Tool
 *
 * POSIX system calls used:
 *   link(2), symlink(2), readlink(2), chmod(2), umask(2), unlink(2),
 *   open(2), read(2), write(2), close(2), stat(2)
 *   clock_gettime(3), getrusage(2)
 *   fgetc(3), fputc(3), fread(3), fwrite(3)
 */

#include "file_ops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <time.h>

/* ═══════════════════════════════════════════════
 * Internal helpers
 * ═══════════════════════════════════════════════ */

static void perror_msg(const char *ctx)
{
    fprintf(stderr, "%s: %s\n", ctx, strerror(errno));
}

/* elapsed wall-clock seconds between two timespec values */
static double ts_diff(struct timespec *start, struct timespec *end)
{
    return (double)(end->tv_sec  - start->tv_sec) +
           (double)(end->tv_nsec - start->tv_nsec) * 1e-9;
}

/* elapsed CPU seconds from two rusage timeval values */
static double tv_diff(struct timeval *a, struct timeval *b)
{
    return (double)(b->tv_sec  - a->tv_sec) +
           (double)(b->tv_usec - a->tv_usec) * 1e-6;
}

/* ═══════════════════════════════════════════════
 * Section 4.5 – File and Link Operations
 * ═══════════════════════════════════════════════ */

/*
 * mylink <existing> <new>
 *   Creates a hard link.  POSIX: link(2).
 */
int cmd_mylink(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "Usage: mylink <existing> <new>\n");
        return -1;
    }
    if (link(argv[1], argv[2]) == -1) {
        perror_msg("mylink");
        return -1;
    }
    printf("Hard link '%s' -> '%s' created.\n", argv[2], argv[1]);
    return 0;
}

/*
 * mysymlink <target> <linkname>
 *   Creates a symbolic link.  POSIX: symlink(2).
 */
int cmd_mysymlink(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "Usage: mysymlink <target> <linkname>\n");
        return -1;
    }
    if (symlink(argv[1], argv[2]) == -1) {
        perror_msg("mysymlink");
        return -1;
    }
    printf("Symbolic link '%s' -> '%s' created.\n", argv[2], argv[1]);
    return 0;
}

/*
 * myreadlink <linkname>
 *   Reads and prints the target of a symbolic link.  POSIX: readlink(2).
 */
int cmd_myreadlink(int argc, char *argv[])
{
    char buf[4096];
    ssize_t n;

    if (argc != 2) {
        fprintf(stderr, "Usage: myreadlink <linkname>\n");
        return -1;
    }
    n = readlink(argv[1], buf, sizeof(buf) - 1);
    if (n == -1) {
        perror_msg("myreadlink");
        return -1;
    }
    buf[n] = '\0';
    printf("%s -> %s\n", argv[1], buf);
    return 0;
}

/*
 * mychmod <octal_mode> <file>
 *   Changes file permissions.  POSIX: chmod(2).
 */
int cmd_mychmod(int argc, char *argv[])
{
    mode_t mode;
    if (argc != 3) {
        fprintf(stderr, "Usage: mychmod <octal_mode> <file>\n");
        return -1;
    }
    mode = (mode_t)strtoul(argv[1], NULL, 8);
    if (chmod(argv[2], mode) == -1) {
        perror_msg("mychmod");
        return -1;
    }
    printf("Permissions of '%s' changed to %s.\n", argv[2], argv[1]);
    return 0;
}

/*
 * myumask [octal_mask]
 *   Get/set process umask.  POSIX: umask(2).
 */
int cmd_myumask(int argc, char *argv[])
{
    mode_t mask;
    if (argc == 1) {
        /* read current umask: set it then restore it */
        mask = umask(0);
        umask(mask);
        printf("%04o\n", (unsigned)mask);
    } else {
        mask = (mode_t)strtoul(argv[1], NULL, 8);
        umask(mask);
        printf("umask set to %04o\n", (unsigned)mask);
    }
    return 0;
}

/*
 * myunlink <file>
 *   Removes a directory entry.  POSIX: unlink(2).
 *
 *   Demo: open the file, unlink it, then read one byte to confirm
 *   continued access through the open file descriptor (the kernel
 *   keeps the inode alive until all fds are closed).
 */
int cmd_myunlink(int argc, char *argv[])
{
    int fd;
    char byte;
    ssize_t n;

    if (argc != 2) {
        fprintf(stderr, "Usage: myunlink <file>\n");
        return -1;
    }

    /* Step 1: open file before unlinking */
    fd = open(argv[1], O_RDONLY);
    if (fd == -1) {
        perror_msg("myunlink: open");
        return -1;
    }

    /* Step 2: unlink – removes directory entry, not the inode yet */
    if (unlink(argv[1]) == -1) {
        perror_msg("myunlink: unlink");
        close(fd);
        return -1;
    }
    printf("Directory entry '%s' removed (unlinked).\n", argv[1]);

    /* Step 3: demonstrate continued fd access after unlink */
    n = read(fd, &byte, 1);
    if (n > 0) {
        printf("Continued fd access after unlink: first byte = 0x%02x  (inode still alive)\n",
               (unsigned char)byte);
    } else if (n == 0) {
        printf("Continued fd access after unlink: file was empty (inode still alive until fd closed).\n");
    } else {
        perror_msg("myunlink: read after unlink");
    }

    close(fd);
    printf("fd closed – inode now freed by the kernel.\n");
    return 0;
}

/* ═══════════════════════════════════════════════
 * Section 4.6 – I/O Buffering Benchmark Tool
 * ═══════════════════════════════════════════════ */

/*
 * bench_create_src – create or overwrite a file of `size` bytes
 *   Filled with pseudo-random bytes (LCG) so compression cannot cheat.
 */
int bench_create_src(const char *path, size_t size)
{
    int fd;
    unsigned char buf[BENCH_BUF_64K];
    size_t written = 0;
    unsigned int rng = 0xDEADBEEFu;

    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1) { perror_msg("bench_create_src: open"); return -1; }

    while (written < size) {
        size_t chunk = sizeof(buf);
        if (chunk > size - written) chunk = size - written;
        for (size_t i = 0; i < chunk; i++) {
            rng = rng * 1664525u + 1013904223u;
            buf[i] = (unsigned char)(rng >> 24);
        }
        ssize_t w;
        size_t off = 0;
        while (off < chunk) {
            w = write(fd, buf + off, chunk - off);
            if (w <= 0) { perror_msg("bench_create_src: write"); close(fd); return -1; }
            off += (size_t)w;
        }
        written += chunk;
    }
    close(fd);
    return 0;
}

/*
 * bench_verify – byte-for-byte comparison of src and dst files
 *   Returns 1 if identical, 0 if different, -1 on I/O error.
 */
int bench_verify(const char *src, const char *dst)
{
    FILE *fs = fopen(src, "rb");
    FILE *fd = fopen(dst, "rb");
    int result = 1;

    if (!fs || !fd) {
        if (fs) fclose(fs);
        if (fd) fclose(fd);
        perror_msg("bench_verify: fopen");
        return -1;
    }

    for (;;) {
        int cs = fgetc(fs);
        int cd = fgetc(fd);
        if (cs == EOF && cd == EOF) break;
        if (cs != cd) { result = 0; break; }
        if (ferror(fs) || ferror(fd)) { result = -1; break; }
    }
    fclose(fs);
    fclose(fd);
    return result;
}

/* ─────────────────────────────────────────────────
 * Four copy kernels (called by bench_copy)
 * ───────────────────────────────────────────────── */

/* Method 1: byte-level syscalls – read()/write() one byte at a time */
static long copy_byte_sc(const char *src, const char *dst)
{
    int sfd = open(src, O_RDONLY);
    int dfd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (sfd == -1 || dfd == -1) { close(sfd); close(dfd); return -1; }

    unsigned char byte;
    long total = 0;
    ssize_t n;
    while ((n = read(sfd, &byte, 1)) == 1) {
        ssize_t w = write(dfd, &byte, 1);
        if (w != 1) { perror_msg("copy_byte_sc: write"); close(sfd); close(dfd); return -1; }
        total++;
    }
    if (n == -1) perror_msg("copy_byte_sc: read");
    close(sfd); close(dfd);
    return (n == -1) ? -1 : total;
}

/* Method 2: buffered syscalls – read()/write() with user-space buffer */
static long copy_buf_sc(const char *src, const char *dst, size_t bufsz)
{
    unsigned char *buf = malloc(bufsz);
    if (!buf) { perror_msg("copy_buf_sc: malloc"); return -1; }

    int sfd = open(src, O_RDONLY);
    int dfd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (sfd == -1 || dfd == -1) { free(buf); close(sfd); close(dfd); return -1; }

    long total = 0;
    ssize_t nr;
    while ((nr = read(sfd, buf, bufsz)) > 0) {
        /* handle short writes */
        ssize_t off = 0;
        while (off < nr) {
            ssize_t nw = write(dfd, buf + off, (size_t)(nr - off));
            if (nw <= 0) { perror_msg("copy_buf_sc: write"); free(buf); close(sfd); close(dfd); return -1; }
            off += nw;
        }
        total += nr;
    }
    if (nr == -1) perror_msg("copy_buf_sc: read");
    free(buf); close(sfd); close(dfd);
    return (nr == -1) ? -1 : total;
}

/* Method 3: char-level stdio – fgetc()/fputc() */
static long copy_char_std(const char *src, const char *dst)
{
    FILE *sf = fopen(src, "rb");
    FILE *df = fopen(dst, "wb");
    if (!sf || !df) { if (sf) fclose(sf); if (df) fclose(df); return -1; }

    long total = 0;
    int c;
    while ((c = fgetc(sf)) != EOF) {
        if (fputc(c, df) == EOF) {
            fprintf(stderr, "copy_char_std: fputc error\n");
            fclose(sf); fclose(df); return -1;
        }
        total++;
    }
    if (ferror(sf)) fprintf(stderr, "copy_char_std: fgetc error\n");
    fclose(sf); fclose(df);
    return total;
}

/* Method 4: block-level stdio – fread()/fwrite() */
static long copy_block_std(const char *src, const char *dst, size_t bufsz)
{
    unsigned char *buf = malloc(bufsz);
    if (!buf) { perror_msg("copy_block_std: malloc"); return -1; }

    FILE *sf = fopen(src, "rb");
    FILE *df = fopen(dst, "wb");
    if (!sf || !df) { free(buf); if (sf) fclose(sf); if (df) fclose(df); return -1; }

    long total = 0;
    size_t nr;
    while ((nr = fread(buf, 1, bufsz, sf)) > 0) {
        size_t nw = fwrite(buf, 1, nr, df);
        if (nw != nr) {
            fprintf(stderr, "copy_block_std: fwrite short write\n");
            free(buf); fclose(sf); fclose(df); return -1;
        }
        total += (long)nw;
    }
    if (ferror(sf)) fprintf(stderr, "copy_block_std: fread error\n");
    free(buf); fclose(sf); fclose(df);
    return total;
}

/* ─────────────────────────────────────────────────
 * bench_copy – runs one copy, measures time
 * ───────────────────────────────────────────────── */
int bench_copy(const char *src, const char *dst,
               copy_method_t method, size_t buf_size,
               bench_result_t *result)
{
    struct timespec t0, t1;
    struct rusage ru0, ru1;
    long bytes;

    /* (re)create destination */
    {
        int fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd == -1) { perror_msg("bench_copy: recreate dst"); return -1; }
        close(fd);
    }

    getrusage(RUSAGE_SELF, &ru0);
    clock_gettime(CLOCK_MONOTONIC, &t0);

    switch (method) {
    case COPY_BYTE_SC:   bytes = copy_byte_sc(src, dst);            break;
    case COPY_BUF_SC:    bytes = copy_buf_sc(src, dst, buf_size);   break;
    case COPY_CHAR_STD:  bytes = copy_char_std(src, dst);           break;
    case COPY_BLOCK_STD: bytes = copy_block_std(src, dst, buf_size);break;
    default:             bytes = -1;
    }

    clock_gettime(CLOCK_MONOTONIC, &t1);
    getrusage(RUSAGE_SELF, &ru1);

    if (bytes < 0) return -1;

    result->bytes_out = bytes;
    result->real_sec  = ts_diff(&t0, &t1);
    result->user_sec  = tv_diff(&ru0.ru_utime, &ru1.ru_utime);
    result->sys_sec   = tv_diff(&ru0.ru_stime, &ru1.ru_stime);
    result->ok        = bench_verify(src, dst);

    return 0;
}

/* ─────────────────────────────────────────────────
 * bench_run_all – full benchmark matrix
 * ───────────────────────────────────────────────── */

static const char *method_name(copy_method_t m)
{
    switch (m) {
    case COPY_BYTE_SC:   return "byte-SC  (read/write 1B)";
    case COPY_BUF_SC:    return "buf-SC   (read/write buf)";
    case COPY_CHAR_STD:  return "char-STD (fgetc/fputc)  ";
    case COPY_BLOCK_STD: return "blk-STD  (fread/fwrite) ";
    default:             return "unknown";
    }
}

int bench_run_all(const char *src)
{
    static const size_t buf_sizes[] = {
        BENCH_BUF_128, BENCH_BUF_1K, BENCH_BUF_8K, BENCH_BUF_64K
    };
    static const copy_method_t methods[] = {
        COPY_BYTE_SC, COPY_BUF_SC, COPY_CHAR_STD, COPY_BLOCK_STD
    };
    const int n_methods  = (int)(sizeof(methods)  / sizeof(methods[0]));
    const int n_bufsizes = (int)(sizeof(buf_sizes) / sizeof(buf_sizes[0]));

    char dst[] = "/tmp/bench_dst_XXXXXX";

    printf("\n╔═══════════════════════════════════════════════════════════════════════════╗\n");
    printf("║          I/O Buffering Benchmark  –  src: %-30s ║\n", src);
    printf("╠═══════════════════════════╦══════════╦══════════╦══════════╦══════════════╣\n");
    printf("║ Method                    ║ BufSize  ║ Real (s) ║ User (s) ║ Sys  (s)     ║\n");
    printf("╠═══════════════════════════╬══════════╬══════════╬══════════╬══════════════╣\n");

    /* create a temporary dest path (mkstemp to get unique name, then close) */
    {
        int tfd = mkstemp(dst);
        if (tfd == -1) { perror_msg("bench_run_all: mkstemp"); return -1; }
        close(tfd);
    }

    for (int mi = 0; mi < n_methods; mi++) {
        copy_method_t m = methods[mi];

        /* byte-SC and char-STD don't use variable buf_size; run once per repr */
        int loop_max = (m == COPY_BUF_SC || m == COPY_BLOCK_STD) ? n_bufsizes : 1;

        for (int bi = 0; bi < loop_max; bi++) {
            size_t bsz = (m == COPY_BYTE_SC || m == COPY_CHAR_STD) ? 1 : buf_sizes[bi];

            double sum_real = 0, sum_user = 0, sum_sys = 0;
            int all_ok = 1;

            for (int rep = 0; rep < BENCH_REPS; rep++) {
                bench_result_t res;
                if (bench_copy(src, dst, m, bsz, &res) != 0) {
                    fprintf(stderr, "bench_copy failed for method %s\n", method_name(m));
                    unlink(dst);
                    return -1;
                }
                sum_real += res.real_sec;
                sum_user += res.user_sec;
                sum_sys  += res.sys_sec;
                if (!res.ok) all_ok = 0;
            }

            char bsz_str[32];
            if (m == COPY_BYTE_SC || m == COPY_CHAR_STD) {
                snprintf(bsz_str, sizeof(bsz_str), "N/A");
            } else if (bsz >= 1024) {
                snprintf(bsz_str, sizeof(bsz_str), "%zu KiB", bsz / 1024);
            } else {
                snprintf(bsz_str, sizeof(bsz_str), "%zu B", bsz);
            }

            printf("║ %-25s ║ %-8s ║ %8.3f ║ %8.3f ║ %8.3f %s   ║\n",
                   method_name(m),
                   bsz_str,
                   sum_real / BENCH_REPS,
                   sum_user / BENCH_REPS,
                   sum_sys  / BENCH_REPS,
                   all_ok ? "✓" : "✗");
        }
        printf("╠═══════════════════════════╬══════════╬══════════╬══════════╬══════════════╣\n");
    }

    printf("║ Repetitions: %-3d           ╚══════════╩══════════╩══════════╩══════════════╝\n",
           BENCH_REPS);
    printf("\n");
    printf("Experiment E4 Analysis:\n");
    printf("  RQ4 – Buffering reduces system-call overhead:\n");
    printf("        byte-SC  issues one syscall per byte (high sys time).\n");
    printf("        buf-SC   batches bytes → far fewer syscalls (low sys time).\n");
    printf("  H1  – Buffered methods outperform byte-level read/write  → see Real column.\n");
    printf("  H2  – blk-STD (fread/fwrite) ≈ buf-SC at equal buf_size → compare rows.\n\n");

    unlink(dst);
    return 0;
}

/* ─────────────────────────────────────────────────
 * cmd_mybench – mini-shell entry point
 * ───────────────────────────────────────────────── */
int cmd_mybench(int argc, char *argv[])
{
    const char *src;
    struct stat st;

    if (argc < 2) {
        fprintf(stderr, "Usage: mybench <src_file>\n");
        return -1;
    }
    src = argv[1];

    /* Create or extend source file if needed */
    if (stat(src, &st) == -1 || (size_t)st.st_size < BENCH_MIN_SRC_SZ) {
        printf("Preparing benchmark source file '%s' (%d MiB)...\n",
               src, (int)(BENCH_MIN_SRC_SZ / (1024 * 1024)));
        if (bench_create_src(src, BENCH_MIN_SRC_SZ) != 0) return -1;
        printf("Source file ready.\n");
    }

    return bench_run_all(src);
}
