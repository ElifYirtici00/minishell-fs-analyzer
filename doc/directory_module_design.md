# Directory and Inode Module

## 1. Module Structure

The module provides directory listing and recursive
logical file-size analysis using POSIX functions.

- `include/dir_manager.h`: Public module interface.
- `src/dir_manager.c`: Directory command implementations.
- `tests/myls_main.c`: Standalone myls entry point.
- `tests/mydu_main.c`: Standalone mydu entry point.
- `tests/test_myls.sh`: Automated myls tests.
- `tests/test_mydu.sh`: Automated mydu tests.

The integration interface is:

    int directory_run(int argc, char **argv);

The function dispatches commands using argv[0].
It returns 0 on success and 1 on failure.

## 2. myls

Supported usage:

    myls -F
    myls -F [directory]

The current directory is used when no path is provided.

Directory entries are read using opendir() and readdir().
Entry names are copied using strdup() and stored in a
dynamic array.

Hidden entries, including "." and "..", are skipped.

File names are sorted in ascending bytewise order using
qsort() and strcmp().

File types are determined using lstat().

| File type | Suffix |
| --- | --- |
| Directory | / |
| Symbolic link | @ |
| Executable regular file | * |
| Non-executable regular file | None |
| Other file types | None |

Executable regular files are identified using S_ISREG()
and the owner, group and other execute permission bits.

Each entry is printed on a separate line.

## 3. mydu

Supported usage:

    mydu
    mydu [directory]
    mydu -n [directory]

The command recursively calculates the logical size
of regular files using st_size.

Hidden files are included, while "." and ".." are skipped.
Symbolic links and special files are not counted.

Symbolic-link targets are not intentionally traversed.
A symbolic link supplied as the final root component
is rejected.

File system objects are identified by their
(st_dev, st_ino) pairs.

Two separate inode lists are maintained:

- Regular-file inodes.
- Visited directory inodes.

By default, hard-linked regular files are counted once.

The -n option disables regular-file deduplication but
does not disable directory cycle detection.

Subdirectory paths are stored dynamically. The current
directory stream is closed before recursive descent.

The output includes:

- Total logical size in bytes.
- Human-readable size in KiB or MiB.
- Number of regular-file entries encountered.
- Number of visited directories.
- Number of traversal errors.

Example:

    Total: 3000 bytes (2.93 KiB)
    Files: 3
    Directories: 3
    Errors: 0

## 4. Error and Resource Management

Errors are reported to stderr with the relevant
operation and path.

Recoverable traversal errors do not stop the analysis
of other accessible entries.

Incomplete mydu results are explicitly marked and
return a nonzero status.

Memory allocations and size calculations are checked.
Allocated names, paths and inode lists are released.

Directory streams are closed before recursive descent.
Only one directory stream is opened at a time by mydu.

## 5. Standalone Build and Testing

Build myls:

    gcc -Wall -Wextra -Wpedantic -Iinclude src/dir_manager.c tests/myls_main.c -o /tmp/myls

Build mydu:

    gcc -Wall -Wextra -Wpedantic -Iinclude src/dir_manager.c tests/mydu_main.c -o /tmp/mydu

Run automated tests:

    bash tests/test_myls.sh
    bash tests/test_mydu.sh

The tests use temporary directories and do not require
root privileges.

Valgrind is used for memory checks when available.

## 6. Experimental Design

### E2 - Directory Traversal (RQ2)

Independent variables:

- Number of files.
- Directory depth.

Recorded results:

- Traversal time.
- Number of files.
- Number of directories.
- Number of errors.

The file count and directory depth will be varied
separately under consistent experimental conditions.

### E3 - Inode Effect (RQ3 and H3)

The same directory tree will be analysed with hard-link
tracking enabled and disabled.

Example dataset:

- Regular file A: 1000 bytes.
- Hard link to file A.
- Regular file B: 2000 bytes.

| Mode | Expected size |
| --- | --- |
| Default | 3000 bytes |
| Without hard-link tracking (-n) | 4000 bytes |

A dataset without hard links will also be used as
a control case.

Experimental measurements will be recorded separately.

## 7. Limitations

Inode tracking uses dynamic arrays and linear searches.
This may affect performance in large directory trees.

Recursive traversal uses the process call stack.

The implementation assumes a stable directory tree.
Concurrent changes may result in partial analysis or
path-resolution races.

Intermediate symbolic links in explicitly supplied
paths may be resolved by the operating system.

## 8. Integration

The mini-shell can dispatch myls and mydu through
directory_run() using the parsed argument array.

The module does not terminate the shell process.
Normal output uses stdout and errors use stderr.

Shell integration is handled separately as a team task.