# File Operations Integration Checks

These checks run through the integrated `minishell`, not only the
standalone file-operations driver.

## Run the complete suite

Run from the repository root:

```sh
make clean
make
bash tests/test_suite.sh
```

The full-mode suite builds the shell with warnings treated as errors and runs
all ten mandatory scenario groups. Test files are created in a temporary
workspace and removed when the suite exits.

## Integrated coverage

The full-mode file-operation group (T08) verifies:

- `mylink` and `mysymlink`: successful creation and filesystem state;
  invalid source/destination cases must return non-zero, print a diagnostic,
  and not create the requested link.
- `myreadlink` and `mychmod`: link-target output and resulting permissions.
- `myumask`: parent-shell mask persistence and file modes before and after
  changing the mask.
- Built-in stdout overwrite and append redirection, plus stderr redirection
  and non-zero status for an invalid command.
- `myunlink`: missing-path negative case with a diagnostic and non-zero
  status; successful unlink also verifies that an already-open descriptor
  remains readable.
- `mycat_bench`: undersized-source failure is invoked separately and its
  own shell exit status is asserted to be non-zero. The test also checks the
  minimum-size diagnostic and confirms that no benchmark output is created.
- `mycat_bench`: missing-source failure returns non-zero and prints a
  diagnostic.
- Recovery after a failed benchmark in the same shell session: later
  commands succeed, and the parent shell's `umask` remains effective.

The benchmark group (T10) verifies all ten output files against the 20 MiB
source byte-for-byte, checks the reported three repetitions, and validates
the expected method/buffer-size rows and successful statuses.

## Verification record

- Test implementation revision: `640c76d992891cb9b4293c8831233f93a3970139`
- GitHub Actions run: [#50665934129](https://github.com/ElifYirtici00/minishell-fs-analyzer/actions/runs/50665934129)
- Revision checked out by that pull-request run: `71d81de6764e066902bee95568310efb70a39796`
- Result: warning-free build; **10 passed, 0 failed, 0 skipped**.
- T10 benchmark verification passed, including byte-for-byte checks for all
  ten output files and three repetitions.

The CI run above is the evidence for the test implementation revision listed
here. The workflow output records the checked-out commit and final group
counts; consult the linked run for the complete machine output.
