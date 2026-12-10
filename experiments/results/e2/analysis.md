# E2 - Directory Traversal Experiment

## Research Question (RQ2)

How does traversal behaviour change as the number of
files and the depth of the directory tree increase?

## Experimental Environment

- Operating system: Linux, WSL2
- Kernel: 6.18.58.1
- Processor: Intel Core i9-13900H
- Logical CPUs: 20
- Available guest memory: approximately 7.57 GiB
- Filesystem type reported by stat: ext2/ext3
- Compiler: GCC 13.3.0
- Python: 3.14.10
- Repetitions: 5 per configuration
- Total measurements: 40

## Methodology

The standalone mydu command was compiled using
-Wall, -Wextra, -Wpedantic and -Werror.

Default inode tracking remained enabled throughout
the experiment.

Each regular file had a logical size of 1024 bytes.
Sparse files were used as test fixtures.

File count and directory depth were varied separately.

Before measurement, each fixture was verified for
its expected file count, directory count, inode
uniqueness and total logical size.

Execution time was measured using
Python's time.perf_counter_ns().

Fixture generation and verification were excluded
from the measured duration.

## Table 1 - File Count Results

| Files | Depth | Mean (ms) | Std. dev. (ms) | Errors |
| ---: | ---: | ---: | ---: | ---: |
| 100 | 0 | 2.369 | 0.195 | 0 |
| 1000 | 0 | 6.512 | 0.316 | 0 |
| 5000 | 0 | 67.991 | 0.380 | 0 |
| 10000 | 0 | 238.986 | 1.820 | 0 |

![Figure 1 - File count versus execution time](file_count_vs_time.png)

Figure 1 shows that execution time increased as the
number of files increased.

Increasing the file count from 1000 to 10000 increased
the mean execution time by approximately 36.7 times.

The increase was not proportional to the file count.
A possible explanation is the linear search used by
the regular-file inode tracking structure.

## Table 2 - Directory Depth Results

| Files | Depth | Directories | Mean (ms) | Std. dev. (ms) |
| ---: | ---: | ---: | ---: | ---: |
| 1000 | 0 | 1 | 6.512 | 0.316 |
| 1000 | 1 | 2 | 6.538 | 0.266 |
| 1000 | 10 | 11 | 7.640 | 0.265 |
| 1000 | 25 | 26 | 8.608 | 0.233 |
| 1000 | 50 | 51 | 11.286 | 0.244 |

The depth-zero result is reused from configuration F2.

![Figure 2 - Directory depth versus execution time](depth_vs_time.png)

Figure 2 shows that increasing directory depth also
increased execution time.

With 1000 files, increasing the depth from 0 to 50
increased mean execution time by approximately 73.3%.

Additional directory operations, recursive calls,
longer paths and inode checks may contribute to
this increase.

## Correctness

All 40 measurements completed successfully.

- All expected file counts were confirmed.
- All expected directory counts were confirmed.
- All expected logical sizes were confirmed.
- No traversal errors were reported.

## Limitations

The experiment was conducted on a single WSL2 system.

Filesystem caches were not cleared between runs.
The measured duration includes process startup and
output capture overhead.

The inode tracking implementation uses dynamic
arrays and linear searches.

The executable was compiled without an explicit
optimization flag.

Sparse files were used, so this experiment evaluates
metadata traversal rather than physical disk read
throughput.

The depth experiment uses a chain-shaped directory
tree with files located in its deepest directory.

These results should not be generalized to every
filesystem, tree structure or hardware configuration.

## Conclusion

RQ2 was answered using 40 recorded measurements.

Under the tested conditions, increasing both the
file count and directory depth increased execution
time.

File count had a particularly strong effect on
execution time, potentially due to inode lookup costs.

All tested configurations produced the expected
logical sizes and counts without traversal errors.

The raw measurements, environment information,
summary table and figures are retained alongside
this document.