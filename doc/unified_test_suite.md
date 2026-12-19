# Unified Automated Test Suite

## Usage

Run the complete acceptance test suite:

    bash tests/test_suite.sh

Run available tests before final integration:

    bash tests/test_suite.sh --partial

## Requirements

- Linux or WSL2
- GCC
- Bash
- Standard Linux utilities
- Valgrind (optional for additional memory checks)

Root privileges are not required.

Shell scripts must use LF line endings.

## Test Scenarios

| ID | Scenario |
| --- | --- |
| T01 | External execution and child waiting |
| T02 | Output overwrite and append |
| T03 | Input redirection |
| T04 | Redirection ordering |
| T05 | Arbitrary file descriptors |
| T06 | myls file classification |
| T07 | mydu traversal and hard links |
| T08 | Links, readlink, chmod and umask |
| T09 | Open descriptor access after unlink |
| T10 | Benchmark output and copy verification |

## Test Structure

- tests/test_suite.sh: Main test runner.
- tests/suite/shell_cases.sh: Shell and redirection tests.
- tests/suite/directory_cases.sh: Directory and inode tests.
- tests/suite/file_cases.sh: File and link operation tests.
- tests/suite/benchmark_cases.sh: Benchmark tests.

Existing standalone directory tests are reused
during partial verification.

## Result Handling

Each scenario is reported as PASS, FAIL or SKIP.

Partial mode permits unavailable modules to be skipped.

Full mode requires all ten scenario groups to pass.
A failed required test produces a nonzero exit status.

Temporary test fixtures are automatically removed
when the test suite exits.

## Current Verification

The initial partial execution produced:

- Passed: 3
- Failed: 0
- Skipped: 7

The external execution, myls and mydu scenarios passed.

Final acceptance testing requires completion of
the remaining modules and shell integration.

## Final Integrated Verification

The complete unified test suite was executed against
integrated revision 7fd2e90ea89542274587f61608eb96921f66515a.

Results:

- Passed: 10
- Failed: 0
- Skipped: 0
- Exit status: 0

Compilation completed without warnings.

All mandatory scenario groups passed, including
redirection, directory traversal, inode tracking,
file operations and benchmark verification.

All ten benchmark configurations reported successful
data verification.

The recorded output is available in
tests/results/final_suite_results.txt.