# MiniShell & File System Analyzer

This university project uses C and Linux/POSIX interfaces to explore process execution, file descriptors, directory traversal, inode identity and buffered I/O. MiniShell parses one command per line. It runs external programs with `fork()` and `execvp()`, waits for the child with `waitpid()`, and applies redirections in order. The shell runs `myumask` in the parent so later commands inherit the new mask.

## Requirements

- **Build and run** on Linux with GCC, the standard C library and POSIX development headers, and GNU Make. No third-party C library is required.
- **Examples and tests** use Bash, a POSIX `sh`, Git for revision metadata, GNU coreutils (including `timeout`, `stat` and `truncate`), `grep`, `awk` and `cmp`. Run as a regular user.
- **Temporary storage** must support hard links, symbolic links and Unix permissions. The unified suite and E3 compile and run programs under `/tmp`, so it must be writable and allow execution.
- **E2 and E3 measurements** require Python 3.7+ and Git. Plotting is optional. Generating all plots requires Matplotlib 3.4 or later.
- **E4** requires GNU Time at `/usr/bin/time` plus `xargs`. Allow about 1 GiB of free temporary space for E4.
- **Optional** Valgrind enables extra memory checks in several standalone tests.

## Build and run

Run Bash examples from the repository root unless indicated otherwise.

```bash
make
./minishell
```

`make all` builds the same executable. Type `exit` or `quit`, or press Ctrl+D on an empty line to end input. The shell returns the last command status. Run `make clean` in Bash to remove the executable, objects and generated dependency files.

For an isolated practice session, start a new shell from Bash in an empty directory. The subshell returns you to the repository root when MiniShell exits.

```bash
bin="$PWD/minishell"
demo=$(mktemp -d)
(cd "$demo" && "$bin")
```

## Command reference

Enter these examples **inside MiniShell**. Brackets indicate optional arguments. Single and double quotes preserve spaces in arguments.

| Syntax | Behavior |
| --- | --- |
| `program [args...]` | Run a program by path or search `PATH`, e.g. `pwd` or `ls -l`. |
| `myls -F [directory]` | List non-hidden entries in bytewise name order. The required `-F` marks directories with `/`, symlinks with `@` and executable regular files with `*`. Defaults to `.`. |
| `mydu [-n] [directory]` | Sum logical regular-file sizes recursively, including hidden files. Defaults to `.`. Count each device/inode pair once unless `-n` is given. Skip symlinks and reject a symlink root. |
| `mylink source target` | Create a hard link on the same filesystem. |
| `mysymlink target link_name` | Store the target path in a symbolic link. Relative targets resolve from the link's directory. |
| `myreadlink link_name` | Print the stored target path. |
| `mychmod mode file` | Set permissions using octal digits up to `07777`. |
| `myumask mask` | Set the file creation mask using octal digits up to `0777`. |
| `myunlink file` | Open a readable file, remove its directory entry and demonstrate access through the open descriptor. **Deletes the named entry.** |
| `mycat_bench source prefix` | Compare four copy methods using a regular source of at least 20 MiB. See [Benchmark](#benchmark). |

Run these lines in order in the practice session.

```text
pwd
mkdir tree
printf hello > tree/data
mylink tree/data tree/hard
mysymlink data tree/link
myreadlink tree/link
mychmod 0640 tree/data
myumask 0077
touch private
myls -F tree
mydu tree
mydu -n tree
myunlink tree/hard
```

Both size reports count two regular-file entries. The totals are 5 bytes and 10 bytes because the entries share an inode. After `myunlink` removes `tree/hard` and closes its demonstration descriptor, the file still exists because `tree/data` remains a hard link to it.

## I/O redirection

| Operator | Effect |
| --- | --- |
| `< file` | Read standard input (fd 0) from a file. |
| `> file`, `>> file` | Create or truncate, or append to, a file on standard output (fd 1). |
| `N> file`, `N>> file` | Redirect decimal descriptor N, including `2>` and `2>>` for standard error. Keep N adjacent to the operator. |
| `2>&1` | Duplicate the current stdout destination onto stderr. |

Continue in the same MiniShell session. The quoted scripts are interpreted by the external `sh`.

```text
printf world >> tree/data
cat < tree/data
myls -F missing 2> errors
sh -c 'printf out; printf err >&2' > both 2>&1
sh -c 'printf out; printf err >&2' 2>&1 > only
sh -c 'printf log >&3' 3> trace
sh -c 'printf more >&3' 3>> trace
exit
```

Redirections apply **left to right**. The first `sh` writes `outerr` to `both`. The second duplicates stdout before redirecting it, so `err` goes to the original stdout and `only` contains `out`. The descriptor 3 examples produce `logmore` in `trace`.

## Testing

```bash
bash tests/test_suite.sh
bash tests/test_suite.sh --partial
```

Both modes first compile the integrated shell from `src/*.c`. A compilation or link failure stops the suite with exit status 1. The suite creates its own fixtures, including the benchmark source. No downloaded data or root access is needed.

**PASS** means a group met its checks. **FAIL** means a check failed and the suite exits nonzero. In `--partial` mode, **SKIP** marks groups omitted by conditional checks for redirection or file-operation sources. Partial mode cannot bypass missing modules needed to build the shell. Only the full run with ten passes and no skips satisfies integration acceptance.

For focused checks, run `bash tests/test_parser.sh` or choose another script in `tests/`.

- Shell and descriptors — `test_process_execution.sh`, `test_redirection.sh`, `test_command_integration.sh`
- Directory commands — `test_myls.sh`, `test_mydu.sh`, `test_directory_integration.sh`
- Files and copying — `test_file_ops.sh`, `test_benchmark.sh`

See the [suite guide](doc/unified_test_suite.md) for scenario details.

## Benchmark

Use a fresh directory because the prefix generates multiple output files and existing copies can be overwritten. In Bash, create a 20 MiB (20,971,520-byte) source and feed one command to MiniShell.

```bash
bin="$PWD/minishell"
bench=$(mktemp -d)
(
  cd "$bench" || exit 1
  dd if=/dev/zero of=source.bin bs=1M count=20 status=none
  printf '%s\n' 'mycat_bench source.bin copy' exit | "$bin"
)
```

The benchmark runs byte-at-a-time `read/write` and `fgetc/fputc`, plus buffered `read/write` and `fread/fwrite` at 128 B, 1 KiB, 8 KiB and 64 KiB. Each of the ten configurations runs three times. The table reports mean elapsed, user and system seconds, with `OK` for successful byte-for-byte verification. The ten final copies remain under `$bench` with names beginning with `copy_`.

The interactive benchmark prepares the destination before timing. It times the copy routine’s file opens, transfer, flushing where applicable and closes. Byte-for-byte verification follows the timed interval. No `fsync()` is performed.

## Reproducing experiments

Use a fresh local clone of the current commit to protect recorded results. E2 and E3 require their output directories to be absent. Move the cloned evidence aside before running them. Run the following in Bash from the original repository root.

```bash
work=$(mktemp -d)
git clone --quiet . "$work/repo" && (
  set -e
  cd "$work/repo"
  make
  RESULTS_FILE="$work/e1.csv" bash experiments/e1/run_experiment.sh
  mv experiments/results/e2 "$work/original-e2"
  mv experiments/results/e3 "$work/original-e3"
  python3 experiments/e2_traversal.py
  python3 experiments/e2_plot.py
  python3 experiments/e3_inode.py
  python3 experiments/e3_plot.py
  bash experiments/run_e4.sh "$work/e4"
)
```

- **E1** compares both redirection orders three times each. `RESULTS_FILE` redirects the CSV away from `experiments/e1/results.csv`.
- **E2** varies file count and directory depth. **E3** compares inode accounting with and without hard-link deduplication. Both compile a standalone `mydu` driver, generate fixtures and write CSVs, logs, environment details and plots under `$work/repo/experiments/results/e2/` and `e3/`. Omit the plot commands if Matplotlib is unavailable.
- **E4** writes `e4-raw.csv`, `e4-means.csv` and `e4-environment.txt` under `$work/e4/`. Use a fresh destination each time. The current runner times the whole driver invocation with GNU Time, including startup, destination preparation, copying, closing and internal verification. It verifies again afterward. It does not call `fsync()`.

Keep the generated directories for inspection or remove them after reviewing the results.

## Project structure and responsibilities

| Path | Purpose |
| --- | --- |
| `Makefile`, `src/main.c` | Build rules and shell entry point |
| `src/`, `include/` | C implementations and public headers |
| `tests/` | Drivers, standalone scripts, unified cases in `suite/` and recorded results in `results/` |
| `experiments/` | E1–E4 runners, plotting scripts and recorded evidence |
| `doc/` | Module designs, verification notes and report sections |

| Team member | Module and review responsibility |
| --- | --- |
| Elif Yırtıcı | [Shell design](doc/mini_shell_design.md), parsing, process execution, redirection, integration and E1 |
| Ahmet Yigit | [Directory and inode analysis](doc/directory_module_design.md), `myls`, `mydu`, unified testing and E2/E3 |
| Hasan Demir | [File operations](doc/file_ops_design.md), [I/O benchmarking](doc/file_ops_benchmark_design.md) and E4 |

## Known limitations

- MiniShell handles one foreground command per line. It has no pipelines, job control, command chaining, built-in `cd`, variable expansion, globbing or command substitution. Quotes group text and backslashes do not implement shell escaping.
- Input redirection accepts only `<`. Descriptor duplication is limited to `2>&1`. Here-documents and descriptor closing are unsupported.
- `mydu` reports logical bytes, which can differ from allocated disk space. Permission errors can leave totals incomplete. Linear inode searches can slow large traversals.
