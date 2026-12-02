#include "shell.h"

#include <stdio.h>

static const char *redirection_name(RedirectionType type)
{
    switch (type) {
    case REDIRECTION_INPUT:
        return "input";
    case REDIRECTION_OUTPUT_TRUNCATE:
        return "output-truncate";
    case REDIRECTION_OUTPUT_APPEND:
        return "output-append";
    case REDIRECTION_DUPLICATE:
        return "duplicate";
    default:
        return "unknown";
    }
}

int main(void)
{
    Command command = {0};
    char error[256];
    int result = shell_read_command(stdin, &command,
                                    error, sizeof(error));

    if (result == 0) {
        command_free(&command);
        return 0;
    }

    if (result < 0) {
        printf("STATUS=ERROR\nERROR=%s\n", error);
        command_free(&command);
        return 1;
    }

    if (command.argv == NULL || command.argv[command.argc] != NULL) {
        printf("STATUS=ERROR\nERROR=argv is not NULL-terminated\n");
        command_free(&command);
        return 1;
    }

    printf("STATUS=OK\nARGC=%zu\n", command.argc);
    printf("ARGV_NULL=1\n");
    for (size_t i = 0; i < command.argc; i++)
        printf("ARG[%zu]=%s\n", i, command.argv[i]);

    printf("REDIR_COUNT=%zu\n", command.redirection_count);
    for (size_t i = 0; i < command.redirection_count; i++) {
        Redirection *redirection = &command.redirections[i];

        printf("REDIR[%zu]=%s,target=%d,source=%d,path=%s\n",
               i, redirection_name(redirection->type),
               redirection->target_fd, redirection->source_fd,
               redirection->path == NULL ? "-" : redirection->path);
    }

    command_free(&command);
    return 0;
}
