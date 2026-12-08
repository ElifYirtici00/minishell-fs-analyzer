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

These findings are preliminary until reproduced against the final integrated
implementation because Issue #24 depends on Issues #9 and #19.

## Experimental environment

| Item | Recorded value |
| --- | --- |
| Operating system | Linux under WSL2 |
| Kernel | `6.18.33.2-microsoft-standard-WSL2` |
| Hardware / CPU | Original run recorded Intel(R) Core(TM) Ultra 9 285H with 1 logical processor visible; the independent review environment exposes 16 logical processors (`nproc` and `nproc --all` both report 16). The original processor visibility cannot be reconstructed from the available record. |
| Compiler | GCC 11.4.0 (Ubuntu 11.4.0-1ubuntu1~22.04.3) |
| Shell used to launch the experiment | GNU Bash 5.1.16 |
| Filesystem | ext4, mounted at the repository path (`/dev/sdd`) |
| Git commit | `d2199a731e08a5c68510fc5ac1026bfde57c662b` |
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
make
./experiments/e1/run_experiment.sh
```

The script creates a fresh temporary directory for each run, feeds the
scenario and `exit` commands to `./minishell`, captures stdout and stderr into
separate files, reads the redirected file directly, records the exit status,
and removes the temporary directory. Each scenario is run three times.

## Actual measured results

The following table is copied from the genuine captures in
`experiments/e1/results.csv` produced by the script on the recorded commit.

| Scenario | Run | Redirection order | Captured stdout | Captured stderr | Output file | Exit status | Correctness |
| --- | ---: | --- | --- | --- | --- | ---: | --- |
| A | 1 | `> out.txt 2>&1` | empty | empty | `stdoutstderr` | 0 | correct |
| A | 2 | `> out.txt 2>&1` | empty | empty | `stdoutstderr` | 0 | correct |
| A | 3 | `> out.txt 2>&1` | empty | empty | `stdoutstderr` | 0 | correct |
| B | 1 | `2>&1 > out.txt` | `stderr` | empty | `stdout` | 0 | correct |
| B | 2 | `2>&1 > out.txt` | `stderr` | empty | `stdout` | 0 | correct |
| B | 3 | `2>&1 > out.txt` | `stderr` | empty | `stdout` | 0 | correct |

All six runs reproduced the expected outcome.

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

H4 is **supported by this preliminary experiment**. Both scenarios matched the
predicted stream destinations in all three repetitions, and both returned
status 0. This is experimental support for the behavior, not a claim about
implementations beyond the tested commit and environment.

## Limitations

- The experiment uses one Linux/WSL2 environment, compiler, filesystem, and
  implementation revision.
- Only a deterministic command and these two redirection orders were tested.
- The shell's original stdout was a regular capture file; when run
  interactively, Scenario B's stderr would instead appear at the terminal.
- The results are preliminary pending reproduction against the final integrated
  Issues #9 and #19 implementation.
- This experiment does not test parent-process descriptor restoration, which is
  outside the scope of Issue #24.
