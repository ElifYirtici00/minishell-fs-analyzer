# Mini-Shell Module Design

## 1. Module objective and scope

The Mini-Shell module provides a small POSIX command shell for the System Programming term project. It reads commands interactively, parses arguments and mandatory redirections, executes external programs, and dispatches the project commands implemented by the other team members.

The design uses simple modular C programming. It does not use MVC, pipes, background execution, job control, variable expansion, command substitution, or full POSIX shell compatibility.

Student 1 is responsible for the shell loop, parsing, process creation, external command execution, redirection coordination, and command dispatch. Directory analysis, file operations, benchmarking, and the implementation of `myumask` remain outside this module.

## 2. File responsibilities

### `src/main.c`

- Print the project banner if required.
- Initialize a small shell state structure.
- Call the shell loop.
- Return the final shell status.

### `include/shell.h`

- Define the public shell data structures.
- Define `Redirection` before `Command` references it.
- Declare shell parsing, execution, and cleanup functions.
- Avoid including `redirection.h`, so the headers do not depend on each other circularly.

### `src/shell.c`

- Read input with `getline()`.
- Ignore empty and whitespace-only commands.
- Parse words, quotes, and redirection tokens.
- Validate syntax.
- Recognize built-in project command names.
- Invoke parent-process commands such as `myumask` through their proposed integration interface.
- Execute external commands with `fork()`, `execvp()`, and `waitpid()`.
- Free all command memory.

### `include/redirection.h`

- Include `shell.h` for the already-defined `Command` type.
- Declare redirection application and parent-descriptor save/restore functions.
- Do not define another `Command` or `Redirection` type.

### `src/redirection.c`

- Apply redirections in stored order.
- Check `open()`, `dup2()`, and `close()` results.
- Handle file descriptor duplication such as `2>&1`.
- Save and restore descriptors for parent-process commands.

## 3. Data structures

All public command-related structures are defined in `shell.h` in dependency order:

```c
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
    char **argv;                 /* NULL-terminated */
    size_t argc;
    Redirection *redirections;   /* Original left-to-right order */
    size_t redirection_count;
} Command;

typedef struct {
    int running;
    int last_status;
} ShellState;
```

The named `struct Command` definition is compatible with any forward declaration of `typedef struct Command Command;`. `Redirection` is defined before it is used by `Command`. No circular header dependency is needed.

The descriptor-save records can remain private to `redirection.c`:

```c
typedef struct {
    int original_fd;
    int saved_fd;
    int was_open;
} SavedDescriptor;
```

## 4. Interactive command loop

The shell loop is:

1. Display the prompt.
2. Read a line with `getline()`.
3. Exit cleanly on EOF.
4. Ignore empty or whitespace-only input.
5. Parse the line into a `Command`.
6. Report a syntax error without forking if parsing fails.
7. Execute the command.
8. Free the command.
9. Continue while `ShellState.running` is true.

Input errors other than EOF are reported. The shell must not retain the line buffer or parsed command after it is no longer needed.

## 5. Command parsing

The parser scans the line from left to right and builds `argv` and the redirection array at the same time. Redirection operators and their filenames are removed from `argv`.

Whitespace outside quotes separates arguments. Single and double quotes preserve whitespace inside an argument, and the quote characters are removed. Variable expansion, command substitution, backslash expansion, and wildcard expansion are not implemented.

The mandatory redirections are:

```text
> file
>> file
< file
2> file
2>&1
N> file
```

`N>` accepts a decimal file descriptor followed by `>`, for example `3>debug.log`. The parser must reject unmatched quotes, a redirection without a target, malformed `2>&1` syntax, invalid descriptors, unsupported operators, and commands that cannot be executed because of invalid syntax.

The parser must preserve the exact redirection order. For example, the records for `command >out 2>&1` must appear in that order.

## 6. Process execution

For an external command, `shell.c` performs the following steps:

1. Call `fork()` and check its return value.
2. In the child, apply all redirections in `redirection.c`.
3. If a child redirection fails, report the error and call `_exit()` with a failure status.
4. Call `execvp(command->argv[0], command->argv)` and check its return value.
5. If `execvp()` returns, report the error and call `_exit(127)`.
6. In the parent, call `waitpid()` and check its return value.
7. Store the resulting status in `ShellState.last_status`.

The parent does not apply external-command redirections. This prevents external commands from changing the shell's own descriptors.

## 7. Redirection handling

Redirections are processed in their original left-to-right order.

- `< file`: `open(path, O_RDONLY)`, then `dup2(fd, STDIN_FILENO)`.
- `> file`: `open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666)`, then `dup2(fd, source_fd)`.
- `>> file`: `open(path, O_WRONLY | O_CREAT | O_APPEND, 0666)`, then `dup2(fd, source_fd)`.
- `N> file`: use the parsed `N` as `source_fd`.
- `2>&1`: call `dup2(STDOUT_FILENO, STDERR_FILENO)`.

Every `open()` and `dup2()` call must be checked. A temporary descriptor is closed after a successful duplication and also on failure paths where it is no longer needed.

When `open()` returns the requested destination descriptor, the implementation must not close that descriptor after `dup2()`. The safe rule is:

```text
if fd != destination_fd:
    dup2(fd, destination_fd)
    close(fd)
else:
    keep fd open
```

For descriptor duplication, if source and destination are equal, no operation is needed and the descriptor must not be closed.

## 8. Parent-process built-in handling

`myumask` is implemented by Student 3 in `file_ops.c`. Student 1 only recognizes the command, validates the shell-level command form, and invokes the proposed function in the parent shell process:

```text
myumask mask
```

No no-argument behavior is introduced. The shell must not implement the umask operation itself.

The proposed call is:

```c
file_operations_run(argc, argv);
```

Before invoking a parent-process command, the shell must:

1. Identify every destination descriptor changed by its redirections.
2. Save the current state of each descriptor, including whether it was originally closed.
3. Apply redirections from left to right.
4. Invoke the command function in the parent.
5. Restore every saved descriptor, even when application or command execution fails.

If saving fails, no redirection is applied and the command is not invoked. If applying a redirection fails, already changed descriptors are restored and the command is not invoked. Restoration is attempted on every path after saving begins.

The implementation must preserve descriptors originally closed by closing them again during restoration. It must close all temporary saved descriptors after restoration.

## 9. Error and resource management

The following return values must be checked explicitly:

- `getline()`;
- `open()`;
- `dup2()`;
- `close()` where failure is relevant to cleanup reporting;
- `fork()`;
- `execvp()`;
- `waitpid()`;
- memory allocation functions.

Errors should identify the operation and relevant path or command, using `perror()` where `errno` describes the failure and `fprintf(stderr, ...)` for syntax and usage errors.

The command cleanup function must free every argument string, the argument array, every redirection path, the redirection array, and the `Command` structure.

### Saved-descriptor conflict rule

Saved descriptors must not conflict with arbitrary `N>` destinations. Before saving, the shell determines the greatest descriptor mentioned by the command. Saved copies are requested above that value, so they cannot be overwritten by any destination in the current command.

The simple POSIX operation proposed for this is:

```c
fcntl(open_fd, F_DUPFD, minimum_safe_fd)
```

`F_DUPFD` is included here as a technical point requiring confirmation that it is covered by the course and assignment. If it is not permitted, the team should agree on a simpler instructor-approved descriptor reservation method before implementation. `F_DUPFD_CLOEXEC`, `dup3()`, and other newer or more advanced variants are intentionally not proposed.

## 10. Proposed integration interfaces

The following interfaces are proposed and remain subject to confirmation by Students 2 and 3:

```c
int directory_run(int argc, char **argv);
int file_operations_run(int argc, char **argv);
```

Both functions should return `0` on success and a nonzero value on failure.

The shell should dispatch the actual assignment command names:

| Module | Commands |
| --- | --- |
| Directory analysis | `myls`, `mydu` |
| File operations and benchmarking | `mylink`, `mysymlink`, `myreadlink`, `mychmod`, `myumask`, `myunlink`, `mycat_bench` |

The shell should call `directory_run()` for directory commands and `file_operations_run()` for file-operation and benchmark commands. It must not implement any of these commands.

The shell's command recognition and invocation should remain simple. A small command-name comparison or static dispatch table is sufficient; a plugin system or general command framework is unnecessary.

## 11. Mandatory requirement coverage

The design covers:

- interactive command reading;
- silent handling of empty commands;
- `argv`-style argument construction;
- whitespace-separated arguments;
- single- and double-quoted arguments;
- removal of redirection tokens from `argv`;
- invalid and incomplete syntax detection;
- external execution with `fork()`, `execvp()`, and `waitpid()`;
- redirection with `open()`, `dup2()`, and `close()`;
- `>`, `>>`, `<`, `2>`, `2>&1`, and `N>`;
- left-to-right redirection processing;
- descriptive errors;
- memory and descriptor cleanup;
- parent-process dispatch for `myumask`;
- integration with the other modules through proposed interfaces.

Pipes, background commands, job control, variable expansion, and full shell compatibility remain outside the scope.

## 12. Incremental implementation plan

1. Confirm shared structure definitions, command names, integration prototypes, and the permitted descriptor-saving API.
2. Add only the minimal declarations to `shell.h` and `redirection.h`.
3. Implement command allocation, dynamic storage, and cleanup.
4. Implement quoted-word parsing, redirection recognition, and syntax validation.
5. Implement child-side redirection processing in left-to-right order.
6. Implement external execution with `fork()`, `execvp()`, and `waitpid()`.
7. Connect parsing and execution through the `getline()` interactive loop.
8. Implement parent descriptor saving, restoration, and failure cleanup for project commands.
9. Add dispatch for the confirmed mandatory command names: `myls`, `mydu`, `mylink`, `mysymlink`, `myreadlink`, `mychmod`, `myumask`, `myunlink`, and `mycat_bench`.
10. Run focused tests and review memory, descriptor, and process cleanup before integration.

## 13. Independent development components

Student 1 can develop and test these components without Students 2 or 3:

- `shell.h` and `redirection.h` type and function declarations;
- command allocation, resizing, and destruction;
- whitespace and quote parsing;
- redirection parsing and syntax errors;
- empty-command handling;
- child-side `open()` and `dup2()` processing;
- external command execution;
- the interactive loop;
- parent descriptor save and restore logic using a temporary local callback for testing.

The shell must not implement directory analysis, file operations, benchmarking, or the behavior of `myumask`.

## 14. Team integration dependencies

The following interfaces remain proposed until confirmed by Students 2 and 3:

```c
int directory_run(int argc, char **argv);
int file_operations_run(int argc, char **argv);
```

The shell will dispatch `myls` and `mydu` to `directory_run()`. It will dispatch `mylink`, `mysymlink`, `myreadlink`, `mychmod`, `myumask`, `myunlink`, and `mycat_bench` to `file_operations_run()`.

Student 3 owns the implementation and argument validation of `myumask mask`. Student 1 only recognizes the mandatory command form and invokes `file_operations_run()` in the parent process so the file-operation module can change the process umask.

Before integration, the team must confirm the function declarations, header location, command status convention, and exact command argument rules.

## 15. Testing strategy

Testing should use small focused test programs, shell sessions, and ordinary POSIX commands. No additional testing framework or production module is required.

- **Parsing:** empty input, whitespace-only input, repeated whitespace, single and double quotes, empty quoted arguments, each mandatory redirection, redirection ordering, unmatched quotes, missing targets, malformed `2>&1`, invalid descriptors, and unsupported operators.
- **Process execution:** successful commands, commands absent from `PATH`, nonzero exit status, `fork()` failure handling, `execvp()` failure handling, and `waitpid()` failure handling.
- **Redirections:** input, truncating output, appending output, `2>`, `2>&1`, arbitrary `N>`, left-to-right combinations, missing files, `open()` failure, `dup2()` failure, and the case where `open()` returns the destination descriptor.
- **Parent commands:** temporary redirection for `myumask mask`, restoration after success, restoration after command failure, restoration after redirection failure, and originally closed descriptors.
- **Memory and resources:** cleanup after parser errors and allocation failures, no command-data leaks after repeated commands, closure of temporary descriptors, and no child process left unreaped.

## 16. Pending technical decisions

- Confirm whether `fcntl(..., F_DUPFD, ...)` is permitted by the instructor or course materials. It remains unresolved until confirmation.
- If `F_DUPFD` is not permitted, obtain approval for the proposed `dup()`-based relocation fallback before implementing it. The fallback must keep saved descriptors outside all current `N>` destinations and close intermediate copies safely.
- Confirm the final header location and declarations for `directory_run()` and `file_operations_run()`.
- Confirm the return-status convention and argument rules for the integrated commands.

This document remains design-only. No C functionality is implemented here.
