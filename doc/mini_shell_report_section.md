# Mini-Shell and Redirection Module

## 1. Architecture and command execution

The mini-shell is a deliberately small POSIX-style command interpreter. Its
interactive loop in `src/shell.c` reads lines with `getline()`, ignores empty
commands, parses non-empty commands, handles `exit` and `quit`, executes the
command, stores its status, frees command storage, and continues until EOF or
an input error. Parsing is left-to-right. Whitespace outside quotes separates
words; single and double quotes preserve whitespace and are removed; adjacent
quoted and unquoted segments form one argument. Unsupported shell features
such as pipes, background jobs, expansion, command substitution, and wildcard
expansion remain outside scope.

Each `Command` contains a NULL-terminated `argv` and a separate ordered array
of `Redirection` records. Consequently, redirection operators and operands do
not become command arguments, while their original order is retained. Syntax
errors are reported without forking, command memory is released on both
success and failure, and the shell continues after recoverable parse or
command errors.

External commands use `fork()`, child-side redirection, `execvp()`, and
`waitpid()`. The child exits with 126 for a redirection failure and 127 for an
`execvp()` failure; ordinary exit statuses are propagated, and signal
termination is represented as 128 plus the signal number. The parent waits
before reading the next command, so no child is left unreaped.

The integrated dispatcher recognizes all nine required project commands:

| Interface | Commands | Process |
|---|---|---|
| `directory_run()` | `myls`, `mydu` | child |
| `file_operations_run()` | `mylink`, `mysymlink`, `myreadlink`, `mychmod`, `myunlink`, `mycat_bench` | child |
| `file_operations_run()` | `myumask` | parent |

Child project commands use the same redirection and wait path as external
commands. Their standard streams are flushed before `_exit()` so buffered
module output is delivered. `myumask` runs in the shell process through
`redirection_run_parent()`, allowing its changed process umask to affect later
children. Its module validation and status are not duplicated by the shell.
Unknown names retain normal external-command behavior.

## 2. Redirection design

Child redirections are applied in stored left-to-right order. The
implementation supports input (`<`), truncating output (`>`), appending output
(`>>`), standard-error output, descriptor duplication (`2>&1`), and arbitrary
decimal output descriptors such as `3>` and `9>`. Files are opened with the
appropriate POSIX flags and then installed with `dup2()`. Temporary open
descriptors are closed unless `open()` returned the requested destination
itself. A child failure cannot alter the shell parent's descriptors.

For the parent-side `myumask` path, the implementation first records every
unique destination and every descriptor referenced as a duplication source.
It determines each descriptor's original open/closed state before allocating
backups. Each originally open descriptor is saved exactly once with `dup()`.
Because `dup()` chooses the lowest available descriptor, a returned backup
that is mentioned by the command is retained temporarily; subsequent `dup()`
calls then skip the reservation and obtain a safe backup. All collision
reservations are closed before applying redirections. This is a traditional
`dup()`/`dup2()` project decision; instructor approval was not received. The
implementation does not use `F_DUPFD`, `F_DUPFD_CLOEXEC`, or `dup3()`.

After all backups succeed, redirections are applied in their original order
and the callback is invoked only after successful setup. Output buffered by
the shell is flushed before parent redirection, and callback output is flushed
before restoration. Open descriptors are restored with `dup2()`; descriptors
that were originally closed are closed again. Saved descriptors and temporary
reservations are cleaned up on success, callback failure, partial setup
failure, and descriptor-saving failure. Restoration is attempted for all
saved records even if an individual restoration operation fails, and failures
are reported. A known non-blocking limitation is that an intermediate
temporary-reservation close failure is reported but is not independently
returned as the final status.

## 3. E1 redirection-order experiment

E1 answers RQ1: **How does left-to-right redirection ordering affect the
destinations of stdout and stderr?** H4 predicts different destinations for
the two orderings because `2>&1` copies the descriptor state that exists at
that point in the sequence. The tested command was:

```sh
sh -c 'printf stdout; printf stderr >&2'
```

From the repository root, the reproducible commands are:

```sh
make clean && make
RESULTS_FILE=/tmp/e1-results.csv ./experiments/e1/run_experiment.sh
```

The runner performed three independent repetitions of each order. The final
integrated CSV contains six successful observations; every run returned 0
and matched the expected byte content:

| Case | Order | Original stdout | Original stderr | `out.txt` |
|---|---|---|---|---|
| A | `> out.txt 2>&1` | empty | empty | `stdoutstderr` |
| B | `2>&1 > out.txt` | `stderr` | empty | `stdout` |

The fresh reproduction on 2026-12-14 used implementation revision
`a589778f6260d9d87f118592ac705624da3fa611`, Linux WSL2 kernel
`6.18.33.2-microsoft-standard-WSL2`, GCC 11.4.0, Bash 5.1.16, and the
repository filesystem reported as `ext2/ext3`. Its generated CSV was
byte-for-byte identical to `experiments/e1/results.csv`. The historical
preliminary verification record is preserved unchanged; final verification
commands and results are in `experiments/e1/final_test_verification.txt`.

These observations support H4 for this command and these two orders. In Case
A, stdout is redirected first and stderr duplicates the new stdout descriptor,
so both strings enter the file. In Case B, stderr first duplicates the
original stdout descriptor; changing stdout afterward does not change stderr,
so `stderr` remains in the original stdout capture while `stdout` enters the
file. The conclusion is limited to the tested implementation and scenarios;
it is not a claim about untested shell features or environments.

## 4. Verification and limitations

The final verification included a warning-free clean build, parser tests (47
PASS checks), process-execution tests (15 passed), redirection tests (39
passed), command-integration tests (42 passed), and the complete unified suite
(10 groups passed, 0 failed, 0 skipped). Relevant Valgrind memory and
descriptor checks embedded in the parser, process, and redirection suites
also passed. The complete command log, revision, date, and environment note
are recorded in `experiments/e1/final_test_verification.txt`.

The module intentionally does not provide pipes, background execution,
expansion, job control, or full POSIX-shell compatibility. Tests cannot claim
exhaustive allocation-failure coverage. Cleanup failures for intermediate
collision reservations are reported but are subject to the non-blocking
status-propagation limitation described above.
