#ifndef SHELL_H
#define SHELL_H

#include <stddef.h>
#include <stdio.h>

typedef enum {
    REDIRECTION_INPUT,
    REDIRECTION_OUTPUT_TRUNCATE,
    REDIRECTION_OUTPUT_APPEND,
    REDIRECTION_DUPLICATE
} RedirectionType;

typedef struct {
    RedirectionType type;
    int source_fd;
    int target_fd;
    char *path;
} Redirection;

typedef struct Command {
    char **argv;
    size_t argc;
    Redirection *redirections;
    size_t redirection_count;
} Command;

typedef struct {
    int running;
    int last_status;
} ShellState;

/*
 * Parse one command line. The error buffer may be NULL.
 * A Command must be zero-initialized before its first use. Unused
 * redirection descriptors are stored as -1.
 */
int command_parse(const char *line, Command *command,
                  char *error, size_t error_size);

/* Release all storage owned by a Command. */
void command_free(Command *command);

/* Read and parse one line: 1 success, 0 EOF, -1 input or parse error. */
int shell_read_command(FILE *input, Command *command,
                       char *error, size_t error_size);

/* Run the interactive shell loop and return its final command status. */
int shell_run(ShellState *state);

#endif
