#define _POSIX_C_SOURCE 200809L

#include "redirection.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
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

typedef struct {
    int descriptor;
    const char *message;
    int status;
} CallbackData;

static int write_callback(void *context)
{
    CallbackData *data = context;

    if (dprintf(data->descriptor, "%s", data->message) < 0)
        return 1;
    return data->status;
}

static int buffered_callback(void *context)
{
    (void)context;
    return printf("buffered\n") < 0 ? 1 : 0;
}

static int run_parent(const char *mode, const char *path, const char *second_path)
{
    Redirection redirections[2] = {0};
    Command command = {
        .argv = NULL,
        .argc = 0,
        .redirections = redirections,
        .redirection_count = 1
    };
    CallbackData data = {
        .descriptor = STDOUT_FILENO,
        .message = "callback\n",
        .status = 0
    };
    int result;

    redirections[0].type = REDIRECTION_OUTPUT_TRUNCATE;
    redirections[0].target_fd = STDOUT_FILENO;
    redirections[0].path = (char *)path;

    if (strcmp(mode, "parent-failure") == 0)
        data.status = 7;
    else if (strcmp(mode, "closed-restore") == 0) {
        if (close(3) == -1 && errno != EBADF)
            return 1;
        redirections[0].target_fd = 3;
        data.descriptor = 3;
    } else if (strcmp(mode, "same-target") == 0) {
        redirections[1] = redirections[0];
        redirections[1].path = (char *)second_path;
        command.redirection_count = 2;
    } else if (strcmp(mode, "partial-failure") == 0) {
        redirections[1].type = REDIRECTION_INPUT;
        redirections[1].target_fd = STDIN_FILENO;
        redirections[1].path = (char *)second_path;
        command.redirection_count = 2;
    }

    result = redirection_run_parent(&command, write_callback, &data);
    if (strcmp(mode, "closed-restore") == 0) {
        if (fcntl(3, F_GETFD) != -1 || errno != EBADF)
            return 1;
        dprintf(STDOUT_FILENO, "closed\n");
    } else {
        dprintf(STDOUT_FILENO, "restored\n");
    }
    if (strcmp(mode, "parent-failure") == 0)
        return result == 7 ? 0 : 1;
    if (strcmp(mode, "partial-failure") == 0)
        return result == -1 ? 0 : 1;
    return result == 0 ? 0 : 1;
}

static int run_buffered(const char *path)
{
    Redirection redirection = {
        .type = REDIRECTION_OUTPUT_TRUNCATE,
        .target_fd = STDOUT_FILENO,
        .path = (char *)path
    };
    Command command = {.redirections = &redirection, .redirection_count = 1};

    if (redirection_run_parent(&command, buffered_callback, NULL) != 0)
        return 1;
    return dprintf(STDOUT_FILENO, "restored\n") < 0 ? 1 : 0;
}

static int run_duplicate_case(const char *mode, const char *path)
{
    Redirection redirections[2] = {
        {.type = REDIRECTION_DUPLICATE, .source_fd = 1, .target_fd = 3},
        {.type = REDIRECTION_DUPLICATE, .source_fd = 3, .target_fd = 9}
    };
    Command command = {.redirections = redirections, .redirection_count = 2};
    CallbackData data = {.descriptor = 9, .message = "collision\n"};
    int result;

    (void)mode;
    if (close(3) == -1 && errno != EBADF)
        return 1;
    if (close(9) == -1 && errno != EBADF)
        return 1;
    result = redirection_run_parent(&command, write_callback, &data);
    if (result != 0 || fcntl(3, F_GETFD) != -1 || errno != EBADF ||
        fcntl(9, F_GETFD) != -1 || errno != EBADF)
        return 1;
    (void)path;
    return 0;
}

static int run_closed_duplicate(void)
{
    Redirection redirection = {
        .type = REDIRECTION_DUPLICATE, .source_fd = 9, .target_fd = 3
    };
    Command command = {.redirections = &redirection, .redirection_count = 1};
    CallbackData data = {.descriptor = STDOUT_FILENO, .message = "unused\n"};

    (void)close(3);
    (void)close(9);
    if (redirection_run_parent(&command, write_callback, &data) != -1)
        return 1;
    return fcntl(3, F_GETFD) == -1 && errno == EBADF &&
           fcntl(9, F_GETFD) == -1 && errno == EBADF ? 0 : 1;
}

static int run_allocation_failure(void)
{
    struct rlimit limit = {.rlim_cur = 4, .rlim_max = 4};
    Redirection redirection = {
        .type = REDIRECTION_DUPLICATE, .source_fd = 1, .target_fd = 3
    };
    Command command = {.redirections = &redirection, .redirection_count = 1};
    CallbackData data = {.descriptor = STDOUT_FILENO, .message = "unused\n"};

    if (setrlimit(RLIMIT_NOFILE, &limit) == -1)
        return 2;
    (void)close(3);
    if (redirection_run_parent(&command, write_callback, &data) != -1)
        return 1;
    return fcntl(3, F_GETFD) == -1 && errno == EBADF ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 3 && (strcmp(argv[1], "parent-success") == 0 ||
                      strcmp(argv[1], "parent-failure") == 0 ||
                      strcmp(argv[1], "closed-restore") == 0))
        return run_parent(argv[1], argv[2], NULL);
    if (argc == 3 && strcmp(argv[1], "buffered") == 0)
        return run_buffered(argv[2]);
    if (argc == 4 && (strcmp(argv[1], "partial-failure") == 0 ||
                      strcmp(argv[1], "same-target") == 0))
        return run_parent(argv[1], argv[2], argv[3]);
    if (argc == 3 && strcmp(argv[1], "collision") == 0)
        return run_duplicate_case(argv[1], argv[2]);
    if (argc == 2 && strcmp(argv[1], "closed-duplicate") == 0)
        return run_closed_duplicate();
    if (argc == 2 && strcmp(argv[1], "allocation-failure") == 0)
        return run_allocation_failure();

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
