# Issue #33 — Final Clean Build and Acceptance Testing

## Acceptance basis

This record covers the integrated checkout after merged PR #51 and records
final PDF verification completed through merged PR #52. It preserves the
historical experimental and verification records; no existing record was
overwritten.

- Tested branch: `feature/33-final-acceptance-testing`
- Tested revision: `a2300468a89795d0658de95b086f10e1a42b6262`
- Revision subject: `Merge pull request #51 from ElifYirtici00/fix/final-file-operations`
- Parent revisions: `993e02763e6cde15f9e50aa0ab22998ef1c222c7` and
  `51c00ecc6c1629f365d8faf4c33288609c932ac3`
- Date: 2026-12-21 (Europe/Istanbul)
- Environment: Linux x86_64; GCC 11.4.0; GNU Make 4.3; Bash 5.1.16;
  Valgrind 3.18.1
- Final PDF verification: merged PR #52 on main commit `c54c25b`
- Worktree status before this document: clean

The checkout’s `.git` file points at the mounted repository metadata used by
the test environment. The revision above is the value reported by the unified
suite and verified with `git log`.

## Clean-build verification

Commands were run from the repository root in this order:

```text
make clean       -> exit 0
make             -> exit 0; all sources compiled and linked
make all         -> exit 0; Nothing to be done for 'all'
gcc -Wall -Wextra -Wpedantic -Werror -Iinclude src/*.c -o /dev/null
                 -> exit 0; no diagnostics
make clean       -> exit 0
```

The final clean left no `src/*.o`, `src/*.d`, or `minishell` artifact in the
repository. The unified suite independently repeated the strict
`-Werror` build and reported `PASS: Warning-free compilation`.

## Test execution and results

### Complete unified suite

Command:

```text
bash tests/test_suite.sh
```

Result: exit 0; **10 passed, 0 failed, 0 skipped**. T01–T10 all passed. The
run included the new post-unlink lseek check:

```text
PASS: lseek repositions an open descriptor before and after unlink
PASS: Open descriptor after unlink
```

All ten benchmark configurations reported `OK` byte-for-byte verification,
with three repetitions per configuration. The suite also reported temporary
workspace cleanup.

### Standalone module and integration tests

Each command below was run as a standalone script and exited 0:

| Test | Result |
| --- | ---: |
| `bash tests/test_parser.sh` | 47 passed, 0 failed |
| `bash tests/test_process_execution.sh` | 15 passed, 0 failed |
| `bash tests/test_redirection.sh` | 39 passed, 0 failed |
| `bash tests/test_command_integration.sh` | 42 passed, 0 failed |
| `bash tests/test_myls.sh` | 10 passed, 0 failed |
| `bash tests/test_mydu.sh` | 12 passed, 0 failed |
| `bash tests/test_directory_integration.sh` | 37 passed, 0 failed |
| `bash tests/test_file_ops.sh` | 33 passed, 0 failed |
| `bash tests/test_benchmark.sh` | 23 passed, 0 failed |

The file-operation test explicitly passed unlink and lseek checks T6.1–T6.8,
including descriptor access after unlink, hard-link preservation, and
nonexistent-file error handling. `tests/test_lseek.c` was also compiled
directly with `-Wall -Wextra -Wpedantic -Werror` and executed independently:

```text
PASS: lseek repositions an open descriptor before and after unlink
```

## Representative Valgrind and resource checks

The standalone suites’ Valgrind checks passed during the runs above. Two
additional direct checks were run with:

```text
valgrind --quiet --leak-check=full --show-leak-kinds=all \
  --track-fds=yes \
  --errors-for-leak-kinds=definite,indirect,possible \
  --error-exitcode=99 ...
```

- Shell external-command execution: exit 0, no Valgrind failure.
- `file_ops_driver myunlink <temporary-file>`: exit 0, no Valgrind failure;
  the directory entry was removed, the open descriptor remained readable,
  and the final descriptor close reported the inode eligible for reclamation.

Temporary fixtures were created under `/tmp` and removed by their harnesses or
explicit cleanup. The unified suite reported its temporary workspace cleanup;
the direct unlink check confirmed the target path was removed; and the final
`make clean` removed all build products. No production source or existing test
was modified.

## Requirement-to-evidence checklist

The checklist maps the mandatory requirements in the assignment/design
materials to fresh evidence or preserved project evidence.

| Requirement | Evidence | Status |
| --- | --- | --- |
| Build and run on Linux with GCC, POSIX headers, and GNU Make | Clean build above; tool versions recorded | PASS |
| Interactive command reading and silent empty-command handling | Parser and process standalone suites; unified T01 | PASS |
| argv-style construction, whitespace, single/double quotes, and quoted empty arguments | `tests/test_parser.sh`: 47 checks | PASS |
| Redirection tokens removed from argv and invalid/incomplete syntax rejected | Parser suite; redirection suite | PASS |
| External execution with `fork()`, `execvp()`, and `waitpid()` | Process suite: 15/15; unified T01 | PASS |
| `<`, `>`, `>>`, `2>`, `2>&1`, arbitrary `N>`, and left-to-right order | Redirection suite: 39/39; unified T02–T05; command integration | PASS |
| Descriptive errors, status propagation, and recovery after failures | Parser, process, directory, and command-integration suites | PASS |
| Memory and descriptor cleanup; no unreaped children | Standalone Valgrind checks; direct Valgrind checks; recovery tests | PASS, subject to limitations below |
| Directory commands `myls` and `mydu` through `directory_run()` | Directory integration 37/37; unified T06–T07 | PASS |
| `myls -F` lists non-hidden entries, classifies directories with `/`, symlinks with `@`, and executable regular files with `*` | `tests/test_myls.sh` classification/order result; `tests/test_directory_integration.sh` T01 and `tests/results/directory_integration_results.txt`; `README.md` command contract | PASS |
| `myls` uses `lstat()` for entry classification, sorts in bytewise name order, and closes its directory stream before output processing | Verified implementation in `src/dir_manager.c` (`lstat`, bytewise sort, `closedir`); classification/order tests above | PASS (source + test evidence) |
| `mydu` recursively reports logical regular-file size, supports `-n` without inode deduplication, deduplicates by device/inode by default, skips symlinks, rejects a symlink root, and handles directory traversal | `tests/test_mydu.sh` 12/12; `tests/test_directory_integration.sh` 37/37 including 3024-byte deduplicated and 4024-byte `-n` totals, hard-link identity, symlink-root rejection; `src/dir_manager.c` inode and symlink logic | PASS |
| `mydu` closes each directory stream before recursive descent and cleans traversal state | Verified implementation in `src/dir_manager.c` (`closedir` before recursion); directory integration and Valgrind/resource evidence | PASS (source + test evidence) |
| File commands `mylink`, `mysymlink`, `myreadlink`, `mychmod`, `myumask`, `myunlink`, and `mycat_bench` through `file_operations_run()` | File operations 33/33; benchmark 23/23; command integration 42/42; unified T08–T10 | PASS |
| `myumask` executes in the parent and persists | File operation T5.6; command-integration persistence checks; unified T08 | PASS |
| Open-descriptor behavior after unlink and lseek after unlink | Unified T09; file-operation T6.1–T6.8; direct lseek run | PASS |
| Benchmark requires a regular source of at least 20 MiB and measures the timed copy interval | `README.md` benchmark contract; `src/file_ops.c` minimum-size and timing implementation; `tests/test_benchmark.sh` B1.3–B1.5 and valid-run checks | PASS |
| Benchmark covers all four methods: byte-level system calls, buffered `read`/`write`, `fgetc`/`fputc`, and buffered `fread`/`fwrite` | `README.md` benchmark description; `include/file_ops.h` method definitions; `src/file_ops.c`; `tests/test_benchmark.sh` B3.3–B3.6 | PASS |
| Benchmark covers all mandatory buffer sizes: 128 B, 1 KiB, 8 KiB, and 64 KiB | `README.md` benchmark contract; `include/file_ops.h`; `tests/test_benchmark.sh` B3.7–B3.10; unified T10 output | PASS |
| Benchmark reports timing fields and verifies every output byte-for-byte, with separate destinations for configurations | `README.md` timing/verification description; `tests/FILE_OPS_INTEGRATION.md`; `tests/test_benchmark.sh` B3.11–B3.13; unified T10’s ten configurations × three repetitions and `OK` rows | PASS |
| Temporary resource cleanup | Unified cleanup result, direct fixture cleanup, final `make clean` | PASS |
| README-required E1–E4 deliverables and reproducibility evidence are retained: E1 CSV, E2/E3 results and analyses, and independently verified E4 results | `README.md` committed-evidence list; existing artifacts under `experiments/e1/`, `experiments/results/e2/`, `experiments/results/e3/`, and `experiments/e4-results/`; no rerun replaced them | PASS (preservation) |
| Final PDF opens successfully and contains exactly 10 A4 pages, including the cover | `doc/Project_Report.pdf` opened successfully; verified through merged PR #52 on main commit `c54c25b` | PASS |
| Final PDF contains all eight required sections, eight numbered tables, and five numbered figures | Verified in `doc/Project_Report.pdf` through merged PR #52 | PASS |
| Final PDF contains all three student names and IDs | Verified in `doc/Project_Report.pdf` through merged PR #52 | PASS |
| Final PDF SHA-256 matches the verified artifact | `79ee548d231b43f3f17a118d3eab3dd015edb084355afed7587b925470d3f07e` | PASS |
| Historical experimental results and verification evidence remain preserved after PDF completion | Existing `experiments/` and `doc/` records remain preserved; PR #52 PDF verification did not replace them | PASS |
| Live demonstration of the integrated application | Tracked separately as issue #34; not performed in this acceptance run | **PENDING — issue #34** |
| Submission packaging, including the final PDF and required deliverables | Tracked separately as issue #35; packaging was not assembled or checked in this run | **PENDING — issue #35** |

## Limitations and preserved caveats

- This acceptance run does not claim full POSIX shell compatibility. Pipes,
  background jobs, job control, variable expansion, command substitution,
  globbing, here-documents, `cd`, and other out-of-scope features remain
  excluded as documented in the assignment materials.
- The tests do not provide exhaustive fault injection for every allocation or
  system-call failure path.
- The previously documented parent-redirection limitation remains: an
  intermediate descriptor-reservation `close()` failure is reported but does
  not independently become the final status from `close_descriptor_list()`;
  normal restoration failures still propagate.
- Valgrind checks use representative shell and file-operation scenarios;
  Valgrind is substantially slower for byte-at-a-time copying, while the
  ordinary suite covers all benchmark configurations.
- Live demonstration and submission packaging remain separate pending tasks
  under issues #34 and #35.

## Final acceptance assessment

Based only on the evidence above, the integrated implementation at revision
`a2300468a89795d0658de95b086f10e1a42b6262` satisfies the tested mandatory
build, integration, standalone-test, unlink/lseek, directory-command,
benchmark, warning-free compilation, resource-cleanup, and representative
Valgrind requirements. No failure was observed in the final clean build or
acceptance suites. Historical records remain intact, and the final PDF was
verified through merged PR #52 on main commit `c54c25b`. Live demonstration
and submission packaging remain pending under issues #34 and #35.

**Assessment: IMPLEMENTATION AND FINAL PDF ACCEPTED ON VERIFIED EVIDENCE; LIVE DEMONSTRATION (#34) AND SUBMISSION PACKAGING (#35) PENDING.**
