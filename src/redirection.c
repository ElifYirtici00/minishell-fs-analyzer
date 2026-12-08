#define _POSIX_C_SOURCE 200809L

#include "redirection.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void report_path_error(const char *operation, const char *path)
{
    fprintf(stderr, "minishell: %s '%s': %s\n",
            operation, path, strerror(errno));
}

static void report_descriptor_error(const char *operation, int descriptor)
{
    fprintf(stderr, "minishell: %s descriptor %d: %s\n",
            operation, descriptor, strerror(errno));
}

static int open_redirection(const Redirection *redirection)
{
    int flags;

    if (redirection->path == NULL) {
        errno = EINVAL;
        return -1;
    }

    switch (redirection->type) {
    case REDIRECTION_INPUT:
        flags = O_RDONLY;
        break;
    case REDIRECTION_OUTPUT_TRUNCATE:
        flags = O_WRONLY | O_CREAT | O_TRUNC;
        break;
    case REDIRECTION_OUTPUT_APPEND:
        flags = O_WRONLY | O_CREAT | O_APPEND;
        break;
    default:
        return -1;
    }

    return open(redirection->path, flags, 0666);
}

int redirection_apply(const Command *command)
{
    if (command == NULL) {
        fprintf(stderr, "minishell: redirection command is null\n");
        return -1;
    }
    if (command->redirection_count != 0 && command->redirections == NULL) {
        fprintf(stderr, "minishell: redirection list is null\n");
        return -1;
    }

    for (size_t i = 0; i < command->redirection_count; i++) {
        const Redirection *redirection = &command->redirections[i];
        int descriptor;

        if (redirection->type == REDIRECTION_DUPLICATE) {
            if (dup2(redirection->source_fd, redirection->target_fd) == -1) {
                report_descriptor_error("duplicate", redirection->source_fd);
                return -1;
            }
            continue;
        }

        descriptor = open_redirection(redirection);
        if (descriptor == -1) {
            report_path_error("open", redirection->path);
            return -1;
        }

        if (descriptor != redirection->target_fd) {
            if (dup2(descriptor, redirection->target_fd) == -1) {
                report_descriptor_error("redirect", redirection->target_fd);
                if (close(descriptor) == -1)
                    report_descriptor_error("close", descriptor);
                return -1;
            }

            if (close(descriptor) == -1) {
                report_descriptor_error("close", descriptor);
                return -1;
            }
        }
    }

    return 0;
}
