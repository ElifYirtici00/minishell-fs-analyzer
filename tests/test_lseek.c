#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    char path[] = "lseek-unlink-test.XXXXXX";
    const char payload[] = "0123456789";
    char actual[4] = {0};
    int fd = -1;
    int result = 1;
    ssize_t n;
    off_t offset;

    fd = mkstemp(path);
    if (fd == -1) {
        perror("mkstemp");
        return 1;
    }

    if (write(fd, payload, sizeof(payload) - 1) !=
        (ssize_t)(sizeof(payload) - 1)) {
        perror("write");
        goto cleanup;
    }

    offset = lseek(fd, 4, SEEK_SET);
    if (offset != 4) {
        if (offset == (off_t)-1) {
            perror("lseek SEEK_SET");
        } else {
            fprintf(stderr, "FAIL: expected offset 4, got %lld\\n",
                    (long long)offset);
        }
        goto cleanup;
    }

    n = read(fd, actual, 3);
    if (n != 3 || memcmp(actual, "456", 3) != 0) {
        fprintf(stderr, "FAIL: read after seeking to offset 4\\n");
        goto cleanup;
    }

    offset = lseek(fd, 0, SEEK_CUR);
    if (offset != 7) {
        fprintf(stderr, "FAIL: SEEK_CUR expected offset 7, got %lld\\n",
                (long long)offset);
        goto cleanup;
    }

    if (unlink(path) == -1) {
        perror("unlink");
        goto cleanup;
    }

    offset = lseek(fd, 1, SEEK_SET);
    if (offset != 1) {
        if (offset == (off_t)-1) {
            perror("lseek after unlink");
        } else {
            fprintf(stderr, "FAIL: expected post-unlink offset 1, got %lld\\n",
                    (long long)offset);
        }
        goto cleanup;
    }

    memset(actual, 0, sizeof(actual));
    n = read(fd, actual, 3);
    if (n != 3 || memcmp(actual, "123", 3) != 0) {
        fprintf(stderr, "FAIL: descriptor could not seek/read after unlink\\n");
        goto cleanup;
    }

    if (close(fd) == -1) {
        fd = -1;
        perror("close");
        goto cleanup;
    }
    fd = -1;
    result = 0;
    puts("PASS: lseek repositions an open descriptor before and after unlink");

cleanup:
    if (fd >= 0 && close(fd) == -1) {
        perror("cleanup close");
        result = 1;
    }
    if (unlink(path) == -1 && errno != ENOENT) {
        perror("cleanup unlink");
        result = 1;
    }
    return result;
}
