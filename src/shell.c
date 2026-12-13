#define _POSIX_C_SOURCE 200809L

#include "dir_manager.h"
#include "file_ops.h"
#include "redirection.h"
#include "shell.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} StringBuilder;

typedef enum {
    PROJECT_COMMAND_EXTERNAL,
    PROJECT_COMMAND_DIRECTORY,
    PROJECT_COMMAND_FILE_OPERATION,
    PROJECT_COMMAND_PARENT
} ProjectCommandKind;

static ProjectCommandKind project_command_kind(const char *name)
{
    if (name == NULL)
        return PROJECT_COMMAND_EXTERNAL;

    if (strcmp(name, "myls") == 0 || strcmp(name, "mydu") == 0)
        return PROJECT_COMMAND_DIRECTORY;

    if (strcmp(name, "myumask") == 0)
        return PROJECT_COMMAND_PARENT;

    if (strcmp(name, "mylink") == 0 ||
        strcmp(name, "mysymlink") == 0 ||
        strcmp(name, "myreadlink") == 0 ||
        strcmp(name, "mychmod") == 0 ||
        strcmp(name, "myunlink") == 0 ||
        strcmp(name, "mycat_bench") == 0)
        return PROJECT_COMMAND_FILE_OPERATION;

    return PROJECT_COMMAND_EXTERNAL;
}

static int project_command_run(const Command *command,
                               ProjectCommandKind kind)
{
    if (command->argc > INT_MAX) {
        fprintf(stderr, "minishell: too many command arguments\n");
        return -1;
    }

    if (kind == PROJECT_COMMAND_DIRECTORY)
        return directory_run((int)command->argc, command->argv);

    return file_operations_run((int)command->argc, command->argv);
}

static int shell_status(int status)
{
    return status < 0 ? 1 : status;
}

typedef struct {
    const Command *command;
} ParentCommandContext;

static int run_parent_project_command(void *context)
{
    ParentCommandContext *parent_context = context;

    return project_command_run(parent_context->command,
                               PROJECT_COMMAND_PARENT);
}

static void set_error(char *error, size_t error_size,
                      const char *format, ...)
{
    va_list arguments;

    if (error == NULL || error_size == 0)
        return;

    va_start(arguments, format);
    (void)vsnprintf(error, error_size, format, arguments);
    va_end(arguments);
}

static void free_redirections(Redirection *redirections,
                              size_t count)
{
    for (size_t i = 0; i < count; i++)
        free(redirections[i].path);

    free(redirections);
}

void command_free(Command *command)
{
    if (command == NULL)
        return;

    for (size_t i = 0; i < command->argc; i++)
        free(command->argv[i]);

    free(command->argv);
    free_redirections(command->redirections,
                      command->redirection_count);
    memset(command, 0, sizeof(*command));
}

static int grow_array(void **items, size_t *capacity,
                      size_t item_size)
{
    size_t new_capacity;
    void *new_items;

    if (*capacity == 0) {
        new_capacity = 8;
    } else {
        if (*capacity > SIZE_MAX / 2 ||
            (*capacity * 2) > SIZE_MAX / item_size) {
            errno = EOVERFLOW;
            return -1;
        }
        new_capacity = *capacity * 2;
    }

    new_items = realloc(*items, new_capacity * item_size);
    if (new_items == NULL)
        return -1;

    *items = new_items;
    *capacity = new_capacity;
    return 0;
}

static int append_argument(Command *command, char *argument,
                           size_t *capacity)
{
    /* Reserve one pointer slot for the terminating NULL. */
    if (*capacity == 0 || command->argc >= *capacity - 1) {
        if (grow_array((void **)&command->argv, capacity,
                       sizeof(*command->argv)) != 0)
            return -1;
    }

    command->argv[command->argc++] = argument;
    command->argv[command->argc] = NULL;
    return 0;
}

static int terminate_arguments(Command *command, size_t *capacity)
{
    if (*capacity == 0 &&
        grow_array((void **)&command->argv, capacity,
                   sizeof(*command->argv)) != 0)
        return -1;

    command->argv[command->argc] = NULL;
    return 0;
}

static int append_redirection(Command *command,
                              const Redirection *redirection,
                              size_t *capacity)
{
    if (command->redirection_count == *capacity &&
        grow_array((void **)&command->redirections, capacity,
                   sizeof(*command->redirections)) != 0)
        return -1;

    command->redirections[command->redirection_count++] = *redirection;
    return 0;
}

static int builder_append(StringBuilder *builder, char character)
{
    if (builder->length + 1 >= builder->capacity) {
        size_t new_capacity;
        char *new_data;

        if (builder->capacity == 0) {
            new_capacity = 16;
        } else {
            if (builder->capacity > SIZE_MAX / 2) {
                errno = EOVERFLOW;
                return -1;
            }
            new_capacity = builder->capacity * 2;
        }

        new_data = realloc(builder->data, new_capacity);
        if (new_data == NULL)
            return -1;

        builder->data = new_data;
        builder->capacity = new_capacity;
    }

    builder->data[builder->length++] = character;
    builder->data[builder->length] = '\0';
    return 0;
}

static char *builder_finish(StringBuilder *builder)
{
    if (builder->data == NULL) {
        builder->data = malloc(1);
        if (builder->data == NULL)
            return NULL;
        builder->data[0] = '\0';
    }

    return builder->data;
}

static int is_space(unsigned char character)
{
    return isspace(character) != 0;
}

static int parse_word(const char *line, size_t *position,
                      char **word, char *error, size_t error_size)
{
    StringBuilder builder = {0};
    int started = 0;

    while (line[*position] != '\0') {
        unsigned char character = (unsigned char)line[*position];

        if (is_space(character) || character == '<' || character == '>')
            break;

        started = 1;

        if (character == '\'' || character == '"') {
            char quote = (char)character;
            (*position)++;

            while (line[*position] != quote && line[*position] != '\0') {
                if (builder_append(&builder, line[*position]) != 0) {
                    set_error(error, error_size,
                              "memory allocation failed while parsing a quoted argument");
                    free(builder.data);
                    return -1;
                }
                (*position)++;
            }

            if (line[*position] == '\0') {
                set_error(error, error_size,
                          "unclosed %c quote", quote);
                free(builder.data);
                return -1;
            }

            (*position)++;
            continue;
        }

        if (builder_append(&builder, (char)character) != 0) {
            set_error(error, error_size,
                      "memory allocation failed while parsing an argument");
            free(builder.data);
            return -1;
        }
        (*position)++;
    }

    if (!started) {
        set_error(error, error_size, "expected an argument");
        free(builder.data);
        return -1;
    }

    *word = builder_finish(&builder);
    if (*word == NULL) {
        set_error(error, error_size,
                  "memory allocation failed while finishing an argument");
        return -1;
    }

    return 0;
}

static int parse_fd(const char *line, size_t start, size_t end,
                    int *file_descriptor)
{
    unsigned long long value = 0;

    for (size_t i = start; i < end; i++) {
        unsigned digit = (unsigned)(line[i] - '0');

        if (value > ((unsigned long long)INT_MAX - digit) / 10)
            return -1;
        value = value * 10 + digit;
    }

    *file_descriptor = (int)value;
    return 0;
}

static int starts_redirection(const char *line, size_t position,
                              size_t *fd_end)
{
    size_t cursor = position;

    if (line[cursor] == '<' || line[cursor] == '>') {
        *fd_end = cursor;
        return 1;
    }

    if (!isdigit((unsigned char)line[cursor]))
        return 0;

    while (isdigit((unsigned char)line[cursor]))
        cursor++;

    if (line[cursor] != '>' && line[cursor] != '<')
        return 0;

    *fd_end = cursor;
    return 1;
}

static int parse_redirection(const char *line, size_t *position,
                             Command *command, size_t *capacity,
                             char *error, size_t error_size)
{
    size_t start = *position;
    size_t fd_end;
    int has_fd = 0;
    int file_descriptor = -1;
    Redirection redirection = {
        .source_fd = -1,
        .target_fd = -1
    };

    if (!starts_redirection(line, start, &fd_end))
        return 1;

    if (fd_end > start) {
        has_fd = 1;
        if (parse_fd(line, start, fd_end, &file_descriptor) != 0) {
            set_error(error, error_size,
                      "file descriptor is too large in redirection");
            return -1;
        }
    }

    *position = fd_end;

    if (line[*position] == '<') {
        if (has_fd) {
            set_error(error, error_size,
                      "file descriptor prefix is not supported for '<'");
            return -1;
        }
        redirection.type = REDIRECTION_INPUT;
        redirection.target_fd = 0;
        (*position)++;
    } else {
        redirection.target_fd = has_fd ? file_descriptor : 1;
        (*position)++;

        if (line[*position] == '&') {
            if (!has_fd || file_descriptor != 2 ||
                line[*position + 1] != '1') {
                set_error(error, error_size,
                          "only the redirection form 2>&1 is supported");
                return -1;
            }

            redirection.type = REDIRECTION_DUPLICATE;
            redirection.source_fd = 1;
            (*position) += 2;

            if (line[*position] != '\0' &&
                !is_space((unsigned char)line[*position]) &&
                line[*position] != '<' && line[*position] != '>') {
                set_error(error, error_size,
                          "invalid characters after 2>&1");
                return -1;
            }
        } else {
            redirection.type = line[*position] == '>'
                               ? REDIRECTION_OUTPUT_APPEND
                               : REDIRECTION_OUTPUT_TRUNCATE;
            if (redirection.type == REDIRECTION_OUTPUT_APPEND)
                (*position)++;
        }
    }

    while (is_space((unsigned char)line[*position]))
        (*position)++;

    if (redirection.type != REDIRECTION_DUPLICATE) {
        if (line[*position] == '\0' || line[*position] == '<' ||
            line[*position] == '>') {
            set_error(error, error_size,
                      "missing operand after redirection");
            return -1;
        }

        if (redirection.type == REDIRECTION_INPUT &&
            (line[*position] == '&' || line[*position] == '|')) {
            set_error(error, error_size,
                      "unsupported operator after input redirection");
            return -1;
        }

        if (line[*position] == '|') {
            set_error(error, error_size,
                      "unsupported operator after output redirection");
            return -1;
        }

        if (parse_word(line, position, &redirection.path,
                       error, error_size) != 0)
            return -1;
    }

    if (append_redirection(command, &redirection, capacity) != 0) {
        free(redirection.path);
        set_error(error, error_size,
                  "memory allocation failed while storing a redirection");
        return -1;
    }

    return 0;
}

int command_parse(const char *line, Command *command,
                  char *error, size_t error_size)
{
    Command parsed = {0};
    size_t argument_capacity = 0;
    size_t redirection_capacity = 0;
    size_t position = 0;

    if (line == NULL || command == NULL) {
        set_error(error, error_size, "parser received a null argument");
        return -1;
    }

    while (line[position] != '\0') {
        char *word;
        int redirection_result;

        while (is_space((unsigned char)line[position]))
            position++;

        if (line[position] == '\0')
            break;

        redirection_result = parse_redirection(
            line, &position, &parsed, &redirection_capacity,
            error, error_size);

        if (redirection_result < 0) {
            command_free(&parsed);
            return -1;
        }

        if (redirection_result == 0)
            continue;

        if (parse_word(line, &position, &word,
                       error, error_size) != 0) {
            command_free(&parsed);
            return -1;
        }

        if (append_argument(&parsed, word, &argument_capacity) != 0) {
            free(word);
            set_error(error, error_size,
                      "memory allocation failed while storing an argument");
            command_free(&parsed);
            return -1;
        }
    }

    if (terminate_arguments(&parsed, &argument_capacity) != 0) {
        set_error(error, error_size,
                  "memory allocation failed while terminating arguments");
        command_free(&parsed);
        return -1;
    }

    command_free(command);
    *command = parsed;
    return 0;
}

int shell_read_command(FILE *input, Command *command,
                       char *error, size_t error_size)
{
    char *line = NULL;
    size_t capacity = 0;
    ssize_t length;
    int result;

    if (input == NULL || command == NULL) {
        set_error(error, error_size, "input stream or command is null");
        return -1;
    }

    command_free(command);
    length = getline(&line, &capacity, input);
    if (length < 0) {
        free(line);
        if (feof(input))
            return 0;
        set_error(error, error_size, "failed to read command input: %s",
                  strerror(errno));
        return -1;
    }

    result = command_parse(line, command, error, error_size);
    free(line);
    return result == 0 ? 1 : -1;
}

static int execute_child_command(const Command *command,
                                 ProjectCommandKind kind)
{
    pid_t child_pid;
    int status;
    pid_t wait_result;

    child_pid = fork();
    if (child_pid == -1) {
        fprintf(stderr, "minishell: fork: %s\n", strerror(errno));
        return 1;
    }

    if (child_pid == 0) {
        if (redirection_apply(command) != 0)
            _exit(126);

        if (kind != PROJECT_COMMAND_EXTERNAL) {
            int command_status = project_command_run(command, kind);

            if (fflush(NULL) == EOF)
                command_status = -1;
            _exit(shell_status(command_status));
        }

        execvp(command->argv[0], command->argv);
        fprintf(stderr, "minishell: %s: %s\n",
                command->argv[0], strerror(errno));
        _exit(127);
    }

    do {
        wait_result = waitpid(child_pid, &status, 0);
    } while (wait_result == -1 && errno == EINTR);

    if (wait_result == -1) {
        fprintf(stderr, "minishell: waitpid: %s\n", strerror(errno));
        return 1;
    }

    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);

    fprintf(stderr, "minishell: child ended in an unexpected state\n");
    return 1;
}

static int shell_is_interactive(FILE *input)
{
    return input == stdin && isatty(STDIN_FILENO);
}

int shell_run(ShellState *state)
{
    Command command = {0};
    char error[256];
    int read_result;
    int interactive;

    if (state == NULL) {
        fprintf(stderr, "minishell: shell state is null\n");
        return 1;
    }

    state->running = 1;
    state->last_status = 0;
    interactive = shell_is_interactive(stdin);

    while (state->running) {
        if (interactive) {
            if (fputs("minishell> ", stdout) == EOF ||
                fflush(stdout) == EOF) {
                fprintf(stderr, "minishell: prompt flush failed\n");
                state->last_status = 1;
                break;
            }
        }

        read_result = shell_read_command(stdin, &command,
                                         error, sizeof(error));
        if (read_result == 0) {
            state->running = 0;
            break;
        }

        if (read_result < 0) {
            if (ferror(stdin)) {
                fprintf(stderr, "minishell: input error: %s\n", error);
                state->last_status = 1;
                state->running = 0;
            } else {
                fprintf(stderr, "minishell: syntax error: %s\n", error);
                state->last_status = 2;
            }
            command_free(&command);
            continue;
        }

        if (command.argc == 0) {
            command_free(&command);
            continue;
        }

        if (strcmp(command.argv[0], "exit") == 0 ||
            strcmp(command.argv[0], "quit") == 0) {
            state->running = 0;
            command_free(&command);
            continue;
        }

        ProjectCommandKind command_kind =
            project_command_kind(command.argv[0]);

        if (command_kind == PROJECT_COMMAND_PARENT) {
            ParentCommandContext context = {.command = &command};

            state->last_status = shell_status(
                redirection_run_parent(&command,
                                       run_parent_project_command,
                                       &context));
        } else {
            state->last_status = execute_child_command(&command,
                                                       command_kind);
        }
        command_free(&command);
    }

    command_free(&command);
    return state->last_status;
}
