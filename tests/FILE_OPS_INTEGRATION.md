# File Operations Integration Checks

These checks run through the integrated `minishell`, not only the standalone
file-operations driver.

Run from the repository root:

```sh
make clean
make
bash tests/test_suite.sh
```

The unified suite's full-mode file-operation group checks:

- hard-link and symbolic-link creation, plus negative cases for `mylink`
  and `mysymlink`;
- `myreadlink` output and `mychmod` permissions;
- `myumask` persistence in the parent shell, including file creation before
  and after a mask change;
- stdout overwrite and append redirection for a project command;
- stderr redirection and a non-zero status for an invalid project command;
- negative `myunlink` verification, including a useful diagnostic and
  non-zero status for a missing path;
- `myunlink` removing the directory entry while the open descriptor remains
  readable;
- successful `mycat_bench` output files, repetition count, and byte-for-byte
  comparison with the source;
- `mycat_bench` rejection of an undersized and a missing source, with
  non-zero status and diagnostic checks;
- recovery after a failed `mycat_bench` in the same shell session, including
  successful later commands and preservation of the parent shell's `umask`.

The suite creates its test files in a temporary working directory and removes
them on exit. A successful run prints the final passed/failed/skipped group
counts. Keep the actual output from the machine where the suite is run; this
file describes the checks and does not claim that they have already passed.
