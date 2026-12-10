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

## E2 - Directory Traversal Experiment

### Methodology

The experiment investigates RQ2 by measuring the effect
of file count and directory depth on traversal time.

Measurements were performed on WSL2 using an Intel
Core i9-13900H processor, GCC 13.3.0 and Python 3.14.10.

Eight configurations were tested with five repetitions
each, producing 40 recorded measurements.

Each regular file had a logical size of 1024 bytes.
Default inode tracking was enabled.

Execution time was measured with time.perf_counter_ns().
Fixture creation and verification were excluded
from the measured duration.

### Results

Table E2-1. Traversal time for different tree configurations.

| Files | Depth | Directories | Mean (ms) | SD (ms) |
| ---: | ---: | ---: | ---: | ---: |
| 100 | 0 | 1 | 2.369 | 0.195 |
| 1000 | 0 | 1 | 6.512 | 0.316 |
| 5000 | 0 | 1 | 67.991 | 0.380 |
| 10000 | 0 | 1 | 238.986 | 1.820 |
| 1000 | 1 | 2 | 6.538 | 0.266 |
| 1000 | 10 | 11 | 7.640 | 0.265 |
| 1000 | 25 | 26 | 8.608 | 0.233 |
| 1000 | 50 | 51 | 11.286 | 0.244 |

![Figure E2-1. File count versus traversal time](../experiments/results/e2/file_count_vs_time.png)

Figure E2-1 shows that increasing the file count from
1000 to 10000 increased mean execution time by
approximately 36.7 times.

![Figure E2-2. Directory depth versus traversal time](../experiments/results/e2/depth_vs_time.png)

Figure E2-2 shows that increasing directory depth
from 0 to 50 increased mean execution time by
approximately 73.3% for 1000 files.

All 40 measurements completed successfully with
zero traversal errors. File counts, directory counts
and logical sizes matched the expected values.

## E3 - Inode Tracking Experiment

### Methodology

The experiment investigates RQ3 and H3 by comparing
logical size calculations with regular-file inode
tracking enabled and disabled.

Three configurations were created, each containing
four regular-file entries with logical sizes of
1000, 2000, 1000 and 1000 bytes.

The configurations contained zero, one and two additional
hard-link entries, respectively.

Device numbers, inode numbers, link counts and file
sizes were independently recorded before measurement.

Each configuration was executed three times in each
mode, producing 18 recorded measurements.

### Results

Table E3-1. Expected and measured logical sizes.

| Hard links | Expected default (B) | Measured default (B) | Expected -n (B) | Measured -n (B) |
| ---: | ---: | ---: | ---: | ---: |
| 0 | 5000 | 5000 | 5000 | 5000 |
| 1 | 4000 | 4000 | 5000 | 5000 |
| 2 | 3000 | 3000 | 5000 | 5000 |

All measured totals matched the expected logical sizes.

![Figure E3-1. Effect of hard-link tracking](../experiments/results/e3/inode_tracking_comparison.png)

Figure E3-1 illustrates the difference between counting
unique file inodes and counting every regular-file entry.

Without hard links, both modes produced identical results.

With one additional hard link, disabling deduplication
increased the reported size by 1000 bytes (25%).

With two additional hard links, the increase was
2000 bytes (66.67%).

All 18 measurements completed with zero traversal errors.

The recorded device and inode pairs confirmed the
expected hard-link relationships.