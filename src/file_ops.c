/*
 * file_ops.c - Implementation of file/link operations and I/O benchmark
 *
 * Section 4.5 - File and Link Operations
 * Section 4.6 - I/O Buffering Benchmark Tool
 */

#define _POSIX_C_SOURCE 200809L

#include "file_ops.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define READLINK_INIT_BUF 4096
#define READLINK_MAX_BUF  (1024 * 1024)

/* ---------------------------------------------------------------------------
 * Internal helpers
 * --------------------------------------------------------------------------- */

static void perror_msg(const char *ctx)
{
    fprintf(stderr, "%s: %s\n", ctx, strerror(errno));
}

/* Cleanup helpers used after an earlier failure: report cleanup errors without
 * replacing the errno that explains the original operation failure. */
static void cleanup_close_fd(int fd, const char *ctx)
{
    int saved_errno = errno;
    if (fd >= 0 && close(fd) == -1) {
        perror_msg(ctx);
    }
    errno = saved_errno;
}

static void cleanup_close_stream(FILE *stream, const char *ctx)
{
    int saved_errno = errno;
    if (stream && fclose(stream) == EOF) {
        perror_msg(ctx);
    }
    errno = saved_errno;
}

static double ts_diff(const struct timespec *start, const struct timespec *end)
{
    return (double)(end->tv_sec - start->tv_sec) +
           (double)(end->tv_nsec - start->tv_nsec) * 1e-9;
}

static double tv_diff(const struct timeval *a, const struct timeval *b)
{
    return (double)(b->tv_sec - a->tv_sec) +
           (double)(b->tv_usec - a->tv_usec) * 1e-6;
}

/*
 * Strictly parses an octal mode string (only digits '0'..'7', non-empty,
 * no sign characters, no trailing garbage, no overflow, within [0, max_mode]).
 */
static int parse_octal_mode(const char *str, mode_t max_mode, mode_t *out_mode)
{
    char *endptr = NULL;
    unsigned long val;

    if (!str || str[0] == '\0') {
        fprintf(stderr, "Invalid octal mode: empty string\n");
        return -1;
    }

    for (size_t i = 0; str[i] != '\0'; i++) {
        if (str[i] < '0' || str[i] > '7') {
            fprintf(stderr, "Invalid octal mode '%s': expected octal digits (0-7)\n", str);
            return -1;
        }
    }

    errno = 0;
    val = strtoul(str, &endptr, 8);
    if (errno == ERANGE || endptr == str || *endptr != '\0') {
        fprintf(stderr, "Invalid octal mode '%s': conversion error\n", str);
        return -1;
    }

    if (val > (unsigned long)max_mode) {
        fprintf(stderr, "Invalid octal mode '%s': out of range (max %04o)\n",
                str, (unsigned int)max_mode);
        return -1;
    }

    *out_mode = (mode_t)val;
    return 0;
}

/*
 * Checks whether <src> and <dst> resolve to the same underlying file
 * (same st_dev and st_ino via stat(), catching same path, hard links,
 * and symbolic-link aliases) before any destructive open/truncation.
 */
static int check_src_dst_collision(const char *src, const char *dst)
{
    struct stat src_st;
    struct stat dst_st;

    if (stat(src, &src_st) == -1) {
        perror_msg("stat source");
        return -1;
    }

    if (stat(dst, &dst_st) == 0) {
        if (src_st.st_dev == dst_st.st_dev && src_st.st_ino == dst_st.st_ino) {
            fprintf(stderr,
                    "Error: source '%s' and destination '%s' refer to the same file\n",
                    src, dst);
            return -1;
        }
    } else if (errno != ENOENT) {
        perror_msg("stat destination");
        return -1;
    }

    return 0;
}

/* ---------------------------------------------------------------------------
 * Section 4.5 - File and Link Operations
 * --------------------------------------------------------------------------- */

int cmd_mylink(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "Usage: mylink <source> <target>\n");
        return -1;
    }
    if (link(argv[1], argv[2]) == -1) {
        perror_msg("mylink");
        return -1;
    }
    printf("Hard link '%s' -> '%s' created.\n", argv[2], argv[1]);
    return 0;
}

int cmd_mysymlink(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "Usage: mysymlink <target> <link_name>\n");
        return -1;
    }
    if (symlink(argv[1], argv[2]) == -1) {
        perror_msg("mysymlink");
        return -1;
    }
    printf("Symbolic link '%s' -> '%s' created.\n", argv[2], argv[1]);
    return 0;
}

int cmd_myreadlink(int argc, char *argv[])
{
    size_t bufsiz = READLINK_INIT_BUF;
    char *buf = NULL;
    ssize_t n;

    if (argc != 2) {
        fprintf(stderr, "Usage: myreadlink <link_name>\n");
        return -1;
    }

    for (;;) {
        char *tmp = realloc(buf, bufsiz);
        if (!tmp) {
            perror_msg("myreadlink: realloc");
            free(buf);
            return -1;
        }
        buf = tmp;

        n = readlink(argv[1], buf, bufsiz);
        if (n == -1) {
            perror_msg("myreadlink");
            free(buf);
            return -1;
        }

        if ((size_t)n < bufsiz) {
            buf[n] = '\0';
            break;
        }

        /* Result filled the entire buffer -> possible truncation */
        if (bufsiz >= READLINK_MAX_BUF) {
            fprintf(stderr, "myreadlink: link target for '%s' truncated (exceeds %d bytes)\n",
                    argv[1], READLINK_MAX_BUF);
            free(buf);
            return -1;
        }
        bufsiz *= 2;
    }

    printf("%s -> %s\n", argv[1], buf);
    free(buf);
    return 0;
}

int cmd_mychmod(int argc, char *argv[])
{
    mode_t mode;

    if (argc != 3) {
        fprintf(stderr, "Usage: mychmod <octal_mode> <file>\n");
        return -1;
    }
    if (parse_octal_mode(argv[1], 07777, &mode) != 0) {
        return -1;
    }
    if (chmod(argv[2], mode) == -1) {
        perror_msg("mychmod");
        return -1;
    }
    printf("Permissions of '%s' changed to %04o.\n", argv[2], (unsigned int)mode);
    return 0;
}

int cmd_myumask(int argc, char *argv[])
{
    mode_t new_mask;
    mode_t old_mask;

    if (argc != 2) {
        fprintf(stderr, "Usage: myumask <octal_mask>\n");
        return -1;
    }
    if (parse_octal_mode(argv[1], 0777, &new_mask) != 0) {
        return -1;
    }

    old_mask = umask(new_mask);
    printf("umask changed from %04o to %04o\n",
           (unsigned int)old_mask, (unsigned int)new_mask);
    return 0;
}

int cmd_myunlink(int argc, char *argv[])
{
    int fd;
    char byte;
    ssize_t n;
    struct stat st;

    if (argc != 2) {
        fprintf(stderr, "Usage: myunlink <file>\\n");
        return -1;
    }

    fd = open(argv[1], O_RDONLY);
    if (fd == -1) {
        perror_msg("myunlink: open");
        return -1;
    }

    if (unlink(argv[1]) == -1) {
        perror_msg("myunlink: unlink");
        if (close(fd) == -1) {
            perror_msg("myunlink: close");
        }
        return -1;
    }

    if (lstat(argv[1], &st) == 0 || errno != ENOENT) {
        fprintf(stderr, "myunlink: verification failed, '%s' still present\\n", argv[1]);
        if (close(fd) == -1) {
            perror_msg("myunlink: close");
        }
        return -1;
    }

    /*
     * Inspect the opened inode, not the pathname: open() follows symbolic
     * links, while unlink() removes the directory entry supplied by the user.
     * st_nlink therefore tells us whether other names still reference the
     * inode held by this descriptor.
     */
    if (fstat(fd, &st) == -1) {
        perror_msg("myunlink: fstat");
        if (close(fd) == -1) {
            perror_msg("myunlink: close");
        }
        return -1;
    }

    printf("Directory entry '%s' removed (unlinked).\\n", argv[1]);

    n = read(fd, &byte, 1);
    if (n == -1) {
        perror_msg("myunlink: post-unlink read");
        if (close(fd) == -1) {
            perror_msg("myunlink: close");
        }
        return -1;
    } else if (n > 0) {
        printf("Continued fd access after unlink: first byte = 0x%02x (inode still alive)\\n",
               (unsigned char)byte);
    } else {
        printf("Continued fd access after unlink: EOF on empty file (inode still alive until close)\\n");
    }

    if (close(fd) == -1) {
        perror_msg("myunlink: close");
        return -1;
    }

    if (st.st_nlink == 0) {
        printf("fd closed - no directory links remain; inode is eligible for reclamation.\\n");
    } else if (st.st_nlink == 1) {
        printf("fd closed - inode remains linked (1 link remains).\\n");
    } else {
        printf("fd closed - inode remains linked (%llu links remain).\\n",
               (unsigned long long)st.st_nlink);
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * Section 4.6 - I/O Buffering Benchmark Tool
 * --------------------------------------------------------------------------- */

int bench_create_src(const char *path, size_t size)
{
    int fd;
    unsigned char buf[BENCH_BUF_64K];
    size_t written = 0;
    unsigned int rng = 0xDEADBEEFu;

    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1) {
        perror_msg("bench_create_src: open");
        return -1;
    }

    while (written < size) {
        size_t chunk = sizeof(buf);
        size_t off = 0;
        if (chunk > size - written) {
            chunk = size - written;
        }
        for (size_t i = 0; i < chunk; i++) {
            rng = rng * 1664525u + 1013904223u;
            buf[i] = (unsigned char)(rng >> 24);
        }
        while (off < chunk) {
            ssize_t w = write(fd, buf + off, chunk - off);
            if (w <= 0) {
                perror_msg("bench_create_src: write");
                cleanup_close_fd(fd, "bench_create_src: cleanup close");
                return -1;
            }
            off += (size_t)w;
        }
        written += chunk;
    }

    if (close(fd) == -1) {
        perror_msg("bench_create_src: close");
        return -1;
    }
    return 0;
}

int bench_verify(const char *src, const char *dst)
{
    FILE *fs = fopen(src, "rb");
    FILE *fd = fopen(dst, "rb");
    int result = 1;

    if (!fs || !fd) {
        perror_msg("bench_verify: fopen");
        cleanup_close_stream(fs, "bench_verify: cleanup fclose src");
        cleanup_close_stream(fd, "bench_verify: cleanup fclose dst");
        return -1;
    }

    for (;;) {
        int cs = fgetc(fs);
        int cd = fgetc(fd);
        if (ferror(fs) || ferror(fd)) {
            perror_msg("bench_verify: fgetc");
            result = -1;
            break;
        }
        if (cs == EOF && cd == EOF) {
            break;
        }
        if (cs != cd) {
            result = 0;
            break;
        }
    }

    if (fclose(fs) == EOF) {
        perror_msg("bench_verify: fclose src");
        result = -1;
    }
    if (fclose(fd) == EOF) {
        perror_msg("bench_verify: fclose dst");
        result = -1;
    }
    return result;
}

/* Method A: byte-level syscalls - read(fd, &c, 1) and write(fd, &c, 1) */
static long copy_byte_sc(const char *src, const char *dst)
{
    int sfd = -1;
    int dfd = -1;
    unsigned char byte;
    long total = 0;
    ssize_t n;

    sfd = open(src, O_RDONLY);
    if (sfd == -1) {
        perror_msg("copy_byte_sc: open src");
        return -1;
    }
    dfd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (dfd == -1) {
        perror_msg("copy_byte_sc: open dst");
        cleanup_close_fd(sfd, "copy_byte_sc: cleanup close src");
        return -1;
    }

    while ((n = read(sfd, &byte, 1)) > 0) {
        ssize_t w = write(dfd, &byte, 1);
        if (w != 1) {
            if (w == -1) {
                perror_msg("copy_byte_sc: write");
            } else {
                fprintf(stderr, "copy_byte_sc: short write\n");
            }
            cleanup_close_fd(sfd, "copy_byte_sc: cleanup close src");
            cleanup_close_fd(dfd, "copy_byte_sc: cleanup close dst");
            return -1;
        }
        total++;
    }
    if (n == -1) {
        perror_msg("copy_byte_sc: read");
        cleanup_close_fd(sfd, "copy_byte_sc: cleanup close src");
        cleanup_close_fd(dfd, "copy_byte_sc: cleanup close dst");
        return -1;
    }

    if (close(sfd) == -1) {
        perror_msg("copy_byte_sc: close src");
        cleanup_close_fd(dfd, "copy_byte_sc: cleanup close dst");
        return -1;
    }
    if (close(dfd) == -1) {
        perror_msg("copy_byte_sc: close dst");
        return -1;
    }
    return total;
}

/* Method B: buffered syscalls - read()/write() with user-space buffer */
static long copy_buf_sc(const char *src, const char *dst, size_t bufsz)
{
    unsigned char *buf = malloc(bufsz);
    int sfd = -1;
    int dfd = -1;
    long total = 0;
    ssize_t nr;

    if (!buf) {
        perror_msg("copy_buf_sc: malloc");
        return -1;
    }

    sfd = open(src, O_RDONLY);
    if (sfd == -1) {
        perror_msg("copy_buf_sc: open src");
        free(buf);
        return -1;
    }
    dfd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (dfd == -1) {
        perror_msg("copy_buf_sc: open dst");
        cleanup_close_fd(sfd, "copy_buf_sc: cleanup close src");
        free(buf);
        return -1;
    }

    while ((nr = read(sfd, buf, bufsz)) > 0) {
        ssize_t off = 0;
        while (off < nr) {
            ssize_t nw = write(dfd, buf + off, (size_t)(nr - off));
            if (nw <= 0) {
                if (nw == -1) {
                    perror_msg("copy_buf_sc: write");
                } else {
                    fprintf(stderr, "copy_buf_sc: zero-byte write\n");
                }
                free(buf);
                cleanup_close_fd(sfd, "copy_buf_sc: cleanup close src");
                cleanup_close_fd(dfd, "copy_buf_sc: cleanup close dst");
                return -1;
            }
            off += nw;
        }
        total += nr;
    }
    if (nr == -1) {
        perror_msg("copy_buf_sc: read");
        free(buf);
        cleanup_close_fd(sfd, "copy_buf_sc: cleanup close src");
        cleanup_close_fd(dfd, "copy_buf_sc: cleanup close dst");
        return -1;
    }

    free(buf);
    if (close(sfd) == -1) {
        perror_msg("copy_buf_sc: close src");
        cleanup_close_fd(dfd, "copy_buf_sc: cleanup close dst");
        return -1;
    }
    if (close(dfd) == -1) {
        perror_msg("copy_buf_sc: close dst");
        return -1;
    }
    return total;
}

/* Method C: char-level stdio - fgetc()/fputc() with int variable */
static long copy_char_std(const char *src, const char *dst)
{
    FILE *sf = NULL;
    FILE *df = NULL;
    long total = 0;
    int c;

    sf = fopen(src, "rb");
    if (!sf) {
        perror_msg("copy_char_std: fopen src");
        return -1;
    }
    df = fopen(dst, "wb");
    if (!df) {
        perror_msg("copy_char_std: fopen dst");
        cleanup_close_stream(sf, "copy_char_std: cleanup fclose src");
        return -1;
    }

    while ((c = fgetc(sf)) != EOF) {
        if (fputc(c, df) == EOF) {
            perror_msg("copy_char_std: fputc");
            cleanup_close_stream(sf, "copy_char_std: cleanup fclose src");
            cleanup_close_stream(df, "copy_char_std: cleanup fclose dst");
            return -1;
        }
        total++;
    }
    if (ferror(sf)) {
        perror_msg("copy_char_std: fgetc");
        cleanup_close_stream(sf, "copy_char_std: cleanup fclose src");
        cleanup_close_stream(df, "copy_char_std: cleanup fclose dst");
        return -1;
    }
    if (fflush(df) == EOF) {
        perror_msg("copy_char_std: fflush");
        cleanup_close_stream(sf, "copy_char_std: cleanup fclose src");
        cleanup_close_stream(df, "copy_char_std: cleanup fclose dst");
        return -1;
    }
    if (fclose(df) == EOF) {
        perror_msg("copy_char_std: fclose dst");
        cleanup_close_stream(sf, "copy_char_std: cleanup fclose src");
        return -1;
    }
    if (fclose(sf) == EOF) {
        perror_msg("copy_char_std: fclose src");
        return -1;
    }
    return total;
}

/* Method D: buffered stdio - fread()/fwrite() */
static long copy_block_std(const char *src, const char *dst, size_t bufsz)
{
    unsigned char *buf = malloc(bufsz);
    FILE *sf = NULL;
    FILE *df = NULL;
    long total = 0;
    size_t nr;

    if (!buf) {
        perror_msg("copy_block_std: malloc");
        return -1;
    }

    sf = fopen(src, "rb");
    if (!sf) {
        perror_msg("copy_block_std: fopen src");
        free(buf);
        return -1;
    }
    df = fopen(dst, "wb");
    if (!df) {
        perror_msg("copy_block_std: fopen dst");
        cleanup_close_stream(sf, "copy_block_std: cleanup fclose src");
        free(buf);
        return -1;
    }

    while ((nr = fread(buf, 1, bufsz, sf)) > 0) {
        size_t nw = fwrite(buf, 1, nr, df);
        if (nw != nr || ferror(df)) {
            perror_msg("copy_block_std: fwrite");
            free(buf);
            cleanup_close_stream(sf, "copy_block_std: cleanup fclose src");
            cleanup_close_stream(df, "copy_block_std: cleanup fclose dst");
            return -1;
        }
        total += (long)nw;
    }
    if (ferror(sf)) {
        perror_msg("copy_block_std: fread");
        free(buf);
        cleanup_close_stream(sf, "copy_block_std: cleanup fclose src");
        cleanup_close_stream(df, "copy_block_std: cleanup fclose dst");
        return -1;
    }

    free(buf);
    if (fflush(df) == EOF) {
        perror_msg("copy_block_std: fflush");
        cleanup_close_stream(sf, "copy_block_std: cleanup fclose src");
        cleanup_close_stream(df, "copy_block_std: cleanup fclose dst");
        return -1;
    }
    if (fclose(df) == EOF) {
        perror_msg("copy_block_std: fclose dst");
        cleanup_close_stream(sf, "copy_block_std: cleanup fclose src");
        return -1;
    }
    if (fclose(sf) == EOF) {
        perror_msg("copy_block_std: fclose src");
        return -1;
    }
    return total;
}

int bench_copy(const char *src, const char *dst,
               copy_method_t method, size_t buf_size,
               bench_result_t *result)
{
    struct timespec t0, t1;
    struct rusage ru0, ru1;
    long bytes;
    int verify_rc;

    if (!src || !dst || !result) {
        fprintf(stderr, "bench_copy: invalid NULL argument\n");
        return -1;
    }

    /* Prevent source/destination collision before opening/truncating dst */
    if (check_src_dst_collision(src, dst) != 0) {
        return -1;
    }

    /* Recreate destination before run */
    {
        int fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd == -1) {
            perror_msg("bench_copy: recreate dst");
            return -1;
        }
        if (close(fd) == -1) {
            perror_msg("bench_copy: close recreated dst");
            return -1;
        }
    }

    if (getrusage(RUSAGE_SELF, &ru0) == -1) {
        perror_msg("bench_copy: getrusage start");
        return -1;
    }
    if (clock_gettime(CLOCK_MONOTONIC, &t0) == -1) {
        perror_msg("bench_copy: clock_gettime start");
        return -1;
    }

    switch (method) {
    case COPY_BYTE_SC:
        bytes = copy_byte_sc(src, dst);
        break;
    case COPY_BUF_SC:
        bytes = copy_buf_sc(src, dst, buf_size);
        break;
    case COPY_CHAR_STD:
        bytes = copy_char_std(src, dst);
        break;
    case COPY_BLOCK_STD:
        bytes = copy_block_std(src, dst, buf_size);
        break;
    default:
        fprintf(stderr, "bench_copy: unknown method %d\n", (int)method);
        return -1;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &t1) == -1) {
        perror_msg("bench_copy: clock_gettime end");
        return -1;
    }
    if (getrusage(RUSAGE_SELF, &ru1) == -1) {
        perror_msg("bench_copy: getrusage end");
        return -1;
    }

    if (bytes < 0) {
        return -1;
    }

    verify_rc = bench_verify(src, dst);
    if (verify_rc < 0) {
        return -1;
    }
    if (verify_rc == 0) {
        fprintf(stderr, "bench_copy: destination verification mismatch for '%s'\n", dst);
        result->ok = 0;
        return -1;
    }

    result->bytes_out = bytes;
    result->real_sec  = ts_diff(&t0, &t1);
    result->user_sec  = tv_diff(&ru0.ru_utime, &ru1.ru_utime);
    result->sys_sec   = tv_diff(&ru0.ru_stime, &ru1.ru_stime);
    result->ok        = 1;

    return 0;
}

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

static const char *method_suffix(copy_method_t m, size_t bsz)
{
    if (m == COPY_BYTE_SC) return "byte_sc";
    if (m == COPY_CHAR_STD) return "char_std";
    if (m == COPY_BUF_SC) {
        switch (bsz) {
        case BENCH_BUF_128: return "buf_sc_128B";
        case BENCH_BUF_1K:  return "buf_sc_1KiB";
        case BENCH_BUF_8K:  return "buf_sc_8KiB";
        case BENCH_BUF_64K: return "buf_sc_64KiB";
        default:            return "buf_sc";
        }
    }
    switch (bsz) {
    case BENCH_BUF_128: return "blk_std_128B";
    case BENCH_BUF_1K:  return "blk_std_1KiB";
    case BENCH_BUF_8K:  return "blk_std_8KiB";
    case BENCH_BUF_64K: return "blk_std_64KiB";
    default:            return "blk_std";
    }
}

int bench_run_all(const char *src, const char *target_prefix)
{
    static const size_t buf_sizes[] = {
        BENCH_BUF_128, BENCH_BUF_1K, BENCH_BUF_8K, BENCH_BUF_64K
    };
    static const copy_method_t methods[] = {
        COPY_BYTE_SC, COPY_BUF_SC, COPY_CHAR_STD, COPY_BLOCK_STD
    };
    const int n_methods  = (int)(sizeof(methods) / sizeof(methods[0]));
    const int n_bufsizes = (int)(sizeof(buf_sizes) / sizeof(buf_sizes[0]));

    if (!src || !target_prefix || target_prefix[0] == '\0') {
        fprintf(stderr, "bench_run_all: invalid arguments\n");
        return -1;
    }

    printf("\n+---------------------------------------------------------------------------+\n");
    printf("| I/O Buffering Benchmark  -  src: %-40s |\n", src);
    printf("+---------------------------+----------+----------+----------+--------------+\n");
    printf("| Method                    | BufSize  | Real (s) | User (s) | Sys  (s)     |\n");
    printf("+---------------------------+----------+----------+----------+--------------+\n");

    for (int mi = 0; mi < n_methods; mi++) {
        copy_method_t m = methods[mi];
        int loop_max = (m == COPY_BUF_SC || m == COPY_BLOCK_STD) ? n_bufsizes : 1;

        for (int bi = 0; bi < loop_max; bi++) {
            size_t bsz = (m == COPY_BYTE_SC || m == COPY_CHAR_STD) ? 1 : buf_sizes[bi];
            char dst_path[4096];
            double sum_real = 0.0, sum_user = 0.0, sum_sys = 0.0;
            int all_ok = 1;
            int nchars;

            nchars = snprintf(dst_path, sizeof(dst_path), "%s_%s",
                              target_prefix, method_suffix(m, bsz));
            if (nchars < 0 || (size_t)nchars >= sizeof(dst_path)) {
                fprintf(stderr, "bench_run_all: destination path too long\n");
                return -1;
            }

            for (int rep = 0; rep < BENCH_REPS; rep++) {
                bench_result_t res;
                if (bench_copy(src, dst_path, m, bsz, &res) != 0) {
                    fprintf(stderr, "bench_copy failed for method %s -> %s\n",
                            method_name(m), dst_path);
                    return -1;
                }
                sum_real += res.real_sec;
                sum_user += res.user_sec;
                sum_sys  += res.sys_sec;
                if (!res.ok) {
                    fprintf(stderr, "bench_run_all: verification failed for %s\n", dst_path);
                    return -1;
                }
            }

            {
                char bsz_str[32];
                if (m == COPY_BYTE_SC || m == COPY_CHAR_STD) {
                    snprintf(bsz_str, sizeof(bsz_str), "N/A");
                } else if (bsz >= 1024) {
                    snprintf(bsz_str, sizeof(bsz_str), "%zu KiB", bsz / 1024);
                } else {
                    snprintf(bsz_str, sizeof(bsz_str), "%zu B", bsz);
                }

                printf("| %-25s | %-8s | %8.3f | %8.3f | %8.3f %s |\n",
                       method_name(m),
                       bsz_str,
                       sum_real / BENCH_REPS,
                       sum_user / BENCH_REPS,
                       sum_sys / BENCH_REPS,
                       all_ok ? "OK " : "BAD");
            }
        }
        printf("+---------------------------+----------+----------+----------+--------------+\n");
    }

    printf("Repetitions: %d\n", BENCH_REPS);
    return 0;
}

int cmd_mycat_bench(int argc, char *argv[])
{
    const char *src;
    const char *target;
    struct stat st;

    if (argc != 3) {
        fprintf(stderr, "Usage: mycat_bench <source> <target>\n");
        return -1;
    }

    src = argv[1];
    target = argv[2];

    if (stat(src, &st) == -1) {
        perror_msg("mycat_bench: stat source");
        return -1;
    }
    if (!S_ISREG(st.st_mode)) {
        fprintf(stderr, "mycat_bench: source '%s' is not a regular file\n", src);
        return -1;
    }
    if ((unsigned long)st.st_size < BENCH_MIN_SRC_SZ) {
        fprintf(stderr,
                "mycat_bench: source '%s' is %ld bytes, minimum required is %lu bytes (20 MiB)\n",
                src, (long)st.st_size, BENCH_MIN_SRC_SZ);
        return -1;
    }

    if (check_src_dst_collision(src, target) != 0) {
        return -1;
    }

    return bench_run_all(src, target);
}

/* ---------------------------------------------------------------------------
 * Mini-Shell Integration Entry Point
 * --------------------------------------------------------------------------- */

typedef struct {
    const char *name;
    int (*handler)(int, char **);
} file_op_cmd_t;

static const file_op_cmd_t FILE_OP_CMDS[] = {
    { "mylink",      cmd_mylink      },
    { "mysymlink",   cmd_mysymlink   },
    { "myreadlink",  cmd_myreadlink  },
    { "mychmod",     cmd_mychmod     },
    { "myumask",     cmd_myumask     },
    { "myunlink",    cmd_myunlink    },
    { "mycat_bench", cmd_mycat_bench },
    { NULL,          NULL            }
};

int file_operations_run(int argc, char **argv)
{
    if (argc < 1 || argv == NULL || argv[0] == NULL) {
        return -1;
    }

    for (const file_op_cmd_t *cmd = FILE_OP_CMDS; cmd->name != NULL; cmd++) {
        if (strcmp(argv[0], cmd->name) == 0) {
            return cmd->handler(argc, argv);
        }
    }

    return 1;
}
