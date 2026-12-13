# E1: Redirection Order Experiment

## Experiment objective

This experiment measures how left-to-right redirection ordering changes the
destinations of standard output and standard error when the checked-out
`minishell` executes the same deterministic command.

The command emits `stdout` on file descriptor 1 and `stderr` on file
descriptor 2:

```sh
sh -c 'printf stdout; printf stderr >&2'
```

The experiment was run through the project executable, not directly through
Bash as a substitute.

## Research question and hypothesis

- **RQ1:** How does left-to-right redirection ordering affect the destinations
  of stdout and stderr?
- **H4:** `command > out.txt 2>&1` sends both streams to `out.txt`, while
  `command 2>&1 > out.txt` sends stdout to `out.txt` and leaves stderr at the
  original stdout destination.

The preliminary experiment was recorded before Issues #9 and #19 were
integrated. The final verification below reproduces the same six-run
experiment against the integrated implementation.

## Experimental environment

| Item | Recorded value |
| --- | --- |
| Execution date | `2026-12-14` |
| Operating system | Linux under WSL2 (`Linux SAMARA 6.18.33.2-microsoft-standard-WSL2`) |
| Kernel | `6.18.33.2-microsoft-standard-WSL2` |
| Hardware / CPU | Intel(R) Core(TM) Ultra 9 285H |
| Available logical processors | 16 (`nproc`) |
| Compiler | GCC 11.4.0 (Ubuntu 11.4.0-1ubuntu1~22.04.3) |
| Shell used to launch the experiment | GNU Bash 5.1.16 |
| Filesystem | ext4 on `/dev/sdd`, reported as `ext2/ext3` by `stat -f` |
| Git commit | `f6ef6825a931cd7ed1b23939cd9caf754f4684c4` (integrated main at experiment time) |
| Executable | `./minishell`, built with the repository Makefile |

## Experimental design

The independent variable is the order of the two redirections:

- Scenario A: `> out.txt 2>&1`
- Scenario B: `2>&1 > out.txt`

The observed outcomes are the separately captured shell stdout, shell stderr,
contents of `out.txt`, exit status, and correctness classification. Controlled
variables are the executable, command, input sequence, temporary-directory
layout, three-run count, locale/environment used by the script, and capture
method. The output filename is unique within each temporary run directory.

## Expected behavior

Redirections are processed from left to right. In Scenario A, stdout is first
opened on `out.txt`; `2>&1` then duplicates that stdout destination onto
stderr, so both strings are expected in the output file. In Scenario B,
`2>&1` first makes stderr refer to the original stdout destination, then
`> out.txt` changes only stdout. Therefore stderr is redirected to the
original stdout destination, which may be a terminal or a capture file
depending on the experimental setup. Here it is the experiment's captured
stdout file.

Expected results are therefore:

| Scenario | Captured stdout | Captured stderr | `out.txt` | Exit status |
| --- | --- | --- | --- | --- |
| A | empty | empty | `stdoutstderr` | 0 |
| B | `stderr` | empty | `stdout` | 0 |

## Reproducible commands and method

From the repository root:

```sh
make clean && make
./experiments/e1/run_experiment.sh
```

The script creates a fresh temporary directory for each run, feeds the
scenario and `exit` commands to `./minishell`, captures stdout and stderr into
separate files, reads the redirected file directly, records the exit status,
and removes the temporary directory. Each scenario is run three times.

## Actual measured results

The preliminary six-run results from commit `64e59cb` remain available in Git
history. The following table is the final six-run verification captured in
`experiments/e1/results.csv` by the existing runner after building the
integrated executable at commit `f6ef682`.

| Scenario | Run | Redirection order | Captured stdout | Captured stderr | Output file | Exit status | Correctness |
| --- | ---: | --- | --- | --- | --- | ---: | --- |
| A | 1 | `> out.txt 2>&1` | empty | empty | `stdoutstderr` | 0 | correct |
| A | 2 | `> out.txt 2>&1` | empty | empty | `stdoutstderr` | 0 | correct |
| A | 3 | `> out.txt 2>&1` | empty | empty | `stdoutstderr` | 0 | correct |
| B | 1 | `2>&1 > out.txt` | `stderr` | empty | `stdout` | 0 | correct |
| B | 2 | `2>&1 > out.txt` | `stderr` | empty | `stdout` | 0 | correct |
| B | 3 | `2>&1 > out.txt` | `stderr` | empty | `stdout` | 0 | correct |

All six final runs reproduced the expected outcome. No result was manually
edited after execution.

## Technical interpretation

The child applies the parsed redirection list in order using `dup2()`.

1. **Scenario A:** `> out.txt` opens the file and duplicates its descriptor
   onto fd 1. `2>&1` then performs `dup2(1, 2)`, so fd 2 points at the same
   open-file destination as fd 1. Both writes reach `out.txt`.
2. **Scenario B:** `2>&1` first performs `dup2(1, 2)`, preserving the original
   fd 1 destination for fd 2. `> out.txt` then duplicates the newly opened
   file onto fd 1 only. The later stdout write reaches `out.txt`; stderr still
   reaches the original stdout destination, captured here as `stderr`.

The equality is about the destination at the time of `dup2()`, not a future
alias that follows later changes to fd 1.

## Hypothesis evaluation

H4 is **supported by the final integrated experiment**. Both scenarios matched
the predicted stream destinations in all three repetitions, and both returned
status 0. This is experimental support for the behavior, not a claim about
implementations beyond the tested commit and environment.

## Limitations

- The experiment uses one Linux/WSL2 environment, compiler, filesystem, and
  implementation revision.
- Only a deterministic command and these two redirection orders were tested.
- The shell's original stdout was a regular capture file; when run
  interactively, Scenario B's stderr would instead appear at the terminal.
- The preliminary measurements were taken before the final integration and are
  preserved in Git history; the committed CSV now contains the final integrated
  verification.
- This experiment does not test parent-process descriptor restoration, which is
  outside the scope of Issue #24.
