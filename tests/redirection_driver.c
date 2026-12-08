#define _POSIX_C_SOURCE 200809L

#include "redirection.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int apply_one(RedirectionType type, int target, int source,
                     const char *path)
{
    Redirection redirection = {
        .type = type,
        .source_fd = source,
        .target_fd = target,
        .path = (char *)path
    };
    Command command = {
        .argv = NULL,
        .argc = 0,
        .redirections = &redirection,
        .redirection_count = 1
    };

    return redirection_apply(&command);
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "equal-open") == 0) {
        if (apply_one(REDIRECTION_DUPLICATE, STDOUT_FILENO,
                      STDOUT_FILENO, NULL) != 0)
            return 1;
        if (fcntl(STDOUT_FILENO, F_GETFD) == -1)
            return 1;
        return dprintf(STDOUT_FILENO, "equal-open\n") < 0 ? 1 : 0;
    }

    if (argc == 2 && strcmp(argv[1], "equal-closed") == 0) {
        int descriptor = 3;

        if (close(descriptor) == -1 && errno != EBADF)
            return 1;
        if (apply_one(REDIRECTION_DUPLICATE, descriptor, descriptor, NULL) == 0)
            return 1;
        return dprintf(STDOUT_FILENO, "equal-closed-apply-failed\n") < 0
                   ? 1 : 0;
    }

    if (argc == 3 && strcmp(argv[1], "open-destination") == 0) {
        int descriptor = 3;

        if (close(descriptor) == -1 && errno != EBADF)
            return 1;
        if (apply_one(REDIRECTION_OUTPUT_TRUNCATE, descriptor, -1,
                      argv[2]) != 0)
            return 1;
        if (dprintf(descriptor, "open-destination\n") < 0)
            return 1;
        return close(descriptor) == -1 ? 1 : 0;
    }

    fprintf(stderr,
            "Usage: %s equal-open | equal-closed | open-destination <path>\n",
            argv[0]);
    return 2;
}
