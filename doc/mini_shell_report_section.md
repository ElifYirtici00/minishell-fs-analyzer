# Mini-Shell and Redirection Module

## 1. Architecture and process execution

The mini-shell reads command lines, parses arguments and mandatory redirections,
executes external programs, and reports their status. Directory analysis, file
operations, benchmarking, and `myumask` remain separate responsibilities until
the planned project-command integration is completed. Pipes, background jobs,
variable expansion, command substitution, wildcard expansion, and full POSIX
shell compatibility are outside the current scope.

The implementation is divided between the public structures in
`include/shell.h`, parsing and the shell loop in `src/shell.c`, child-side
redirection in `src/redirection.c`, and the entry point in `src/main.c`.
`main()` initializes `ShellState` and calls `shell_run()`. The loop reads one
line with `getline()`, parses it into a `Command`, ignores empty commands,
handles `exit` and `quit`, executes other commands, records the status, frees
the command, and continues until EOF or an input failure.

External execution uses `fork()`. The child applies its ordered redirections
and calls `execvp()`. A redirection failure exits with status 126; an
`execvp()` failure exits with status 127. The parent waits with `waitpid()`
and retries an interrupted wait. Normal exit status is returned with
`WEXITSTATUS`; a signal-terminated child is represented as 128 plus the signal
number. Syntax errors and child failures are reported while allowing later
commands to run. Because external redirections are applied only after
`fork()`, they cannot change the shell parent’s descriptors.

Project-command dispatch and parent-process descriptor save/restore are not
implemented in this revision. They must not be presented as completed features.

## 2. Command parsing and ownership

`command_parse()` scans input from left to right. Whitespace outside quotes
separates words. Single and double quotes preserve characters, including
whitespace, and the quote characters are removed. Quoted and unquoted segments
may be adjacent, and quoted empty arguments are retained. The parser builds a
NULL-terminated `argv` array and a separate ordered redirection array; each
redirection operator and operand is therefore excluded from `argv`.

The supported forms are `<`, `>`, `>>`, `2>`, decimal-descriptor output such as
`3>file`, and `2>&1`. The parser rejects unmatched quotes, missing operands,
unsupported descriptor forms, malformed duplication syntax, oversized
descriptors, and unsupported operators. Redirection characters inside quoted
words are treated as ordinary characters. Empty or whitespace-only input
produces an empty command without forking.

`command_free()` releases argument strings, the argument vector, redirection
paths, and the redirection array. Parser and input failure paths release
partially constructed command data and the temporary `getline()` buffer.
These are code-level ownership guarantees; the automated evidence for the
tested cleanup paths is recorded separately below.

## 3. Redirection design

`redirection_apply()` processes records in their original left-to-right order.
Input uses `open(path, O_RDONLY)` and duplicates the descriptor to fd 0.
`>` uses `O_WRONLY | O_CREAT | O_TRUNC`, `>>` uses
`O_WRONLY | O_CREAT | O_APPEND`, and both duplicate the opened descriptor to
the requested target. New files use mode 0666 subject to the process umask.
`2>&1` performs `dup2(1, 2)`. `open()`, `dup2()`, and relevant `close()` calls
are checked; temporary descriptors are closed after duplication, while a
descriptor already equal to its requested target is retained.

The child-only boundary also explains the two E1 scenarios. With
`>out.txt 2>&1`, stdout is first changed to `out.txt`, and stderr is then
duplicated from that new stdout destination, so both streams reach the file.
With `2>&1 >out.txt`, stderr first receives the original stdout destination;
the later output redirection changes stdout only. Thus stdout reaches
`out.txt`, while stderr remains at the original stdout destination.

## 4. Testing and experimental evidence

The parser, process-execution, and redirection suites were rerun on
2026-12-09 (Europe/Istanbul) at implementation commit
`64e59cb9ad19da2118e28a2ab40d3b9294005b24`. The exact commands, exit statuses,
summaries, Valgrind results, and intentionally skipped pending checks are
recorded in `experiments/e1/preliminary_test_verification.txt`.

The suites exercise parsing, quotation handling, malformed syntax, process
status propagation, recovery after errors, standard and arbitrary-descriptor
redirection, ordering, child descriptor isolation, and selected memory and
descriptor cleanup paths. They do not constitute comprehensive allocation-
failure or input-error testing. Parent-process descriptor save/restore remains
explicitly skipped pending the planned integration decision.

## 5. E1 methodology and results

E1 addresses **RQ1: How does left-to-right redirection ordering affect the
destinations of stdout and stderr?** **H4** predicts that
`command > out.txt 2>&1` sends both streams to `out.txt`, whereas
`command 2>&1 > out.txt` sends stdout to `out.txt` and stderr to the original
stdout destination.

The tested command was `sh -c 'printf stdout; printf stderr >&2'`. The
independent variable was the order of the two redirections. The executable,
command, input sequence, temporary-directory method, capture method, and three
repetitions per scenario were controlled. The recorded environment was Linux
under WSL2, kernel `6.18.33.2-microsoft-standard-WSL2`, GCC 11.4.0, Bash
5.1.16, and ext4. The recorded run identified an Intel Core Ultra 9 285H with
one logical processor visible; an independent review environment exposed 16.
This historical visibility discrepancy cannot be reconstructed from the
available record.

From the repository root, the experiment is reproduced with:

```sh
make
./experiments/e1/run_experiment.sh
```

**Table 1. Recorded E1 observations by redirection order.** The capture
columns refer to the shell’s separate stdout and stderr files.

| Scenario | Redirection order | Captured stdout | Captured stderr | `out.txt` | Exit status | Runs |
|---|---|---|---|---|---:|---:|
| A | `> out.txt 2>&1` | empty | empty | `stdoutstderr` | 0 | 1–3 |
| B | `2>&1 > out.txt` | `stderr` | empty | `stdout` | 0 | 1–3 |

These are the six rows recorded in `experiments/e1/results.csv`: three
identical correct rows for each scenario. Every run matched the expected
destination pattern and returned status 0. Therefore RQ1 is answered for this
command, these two orders, the recorded implementation revision, and this
setup. H4 is supported as preliminary evidence, not as a claim about
untested commands, environments, or future integrated implementations.

## 6. Limitations and pending work

Parent-process descriptor save/restore is pending implementation and instructor
confirmation. Project-command integration is incomplete, so the final report
must not present the proposed `directory_run()` or `file_operations_run()`
dispatch as implemented. E1 is preliminary and must be reproduced against the
final integrated implementation after Issues #19 and #24 are complete. The
historical CPU visibility discrepancy must remain explicitly separated from
the current review environment. This contribution therefore remains
preliminary for later incorporation into the team report.
