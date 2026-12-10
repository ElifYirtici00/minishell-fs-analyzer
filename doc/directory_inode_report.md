# Directory and Inode Analysis

## Module Design and Implementation

The directory and inode analysis module was developed
in C using Linux/POSIX interfaces. Its public entry point,
directory_run(int argc, char **argv), provides command
dispatch for myls and mydu.

### Directory Listing (myls)

The myls -F command reads directory entries using
opendir() and readdir(). Entry names are copied into
dynamically allocated storage before readdir() reuses
its internal buffer.

The lstat() function is used instead of stat() because
symbolic links must be classified without following
their targets.

Directories receive the / suffix, symbolic links
receive @, and executable regular files receive *.
Names are sorted in ascending bytewise order.

### Recursive Size Analysis (mydu)

The mydu command recursively traverses directory trees
and calculates the logical size of regular files using
st_size. Hidden files are included, while "." and "..",
symbolic links and special files are excluded from
size calculations.

File identity is determined using the combination
of st_dev and st_ino. Separate inode lists are maintained
for regular files and visited directories.

By default, multiple names referring to the same regular
file inode contribute to the total size only once.

The -n option disables regular-file deduplication while
preserving directory cycle detection.

### Resource Management

Directory streams are closed before recursive descent,
preventing open directory descriptors from accumulating
with increasing tree depth.

Dynamic allocations are checked and released.
Recoverable access errors are reported without stopping
the traversal of other accessible entries. Incomplete
results are explicitly identified.

The module reports logical size in bytes and KiB/MiB,
regular-file entry counts, visited directory counts
and traversal errors.