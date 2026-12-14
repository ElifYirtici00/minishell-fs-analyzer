# File Operations Integration Checks

These checks run through the integrated `minishell`, not only the standalone
file-operations driver.

Run from the repository root:

```sh
make clean
make
bash tests/test_suite.sh
```

The unified suite's file-operation group checks:

- hard-link and symbolic-link creation;
- `myreadlink` output and `mychmod` permissions;
- `myumask` persistence in the parent shell, verified by creating files
  before and after changing the mask;
- stdout overwrite and append redirection for a project command;
- stderr redirection and a non-zero status for an invalid project command;
- continuation to the next command after a project command fails;
- `myunlink` removing the directory entry while the open descriptor remains
  readable;
- `mycat_bench` output files, repetition count, and byte-for-byte comparison
  with the source.

The suite creates its test files in a temporary working directory and removes
them on exit. A successful run prints the final passed/failed/skipped group
counts. Keep the actual output from the machine where the suite is run; this
file describes the checks and does not claim that they have already passed.
