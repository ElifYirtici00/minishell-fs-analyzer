# E3 - Inode Tracking Experiment

## Research Question (RQ3)

What deviation arises in the computed total file size
when hard links are not tracked?

## Hypothesis (H3)

Disabling hard-link tracking may inflate the computed
logical file size by counting the same inode more than once.

## Methodology

Three controlled directory trees were created.

Each tree contained four regular-file entries with
logical sizes of 1000, 2000, 1000 and 1000 bytes.

The number of hard links was varied while the file-entry
count, directory count and entry sizes remained constant.

- E3-A: Four independent regular files.
- E3-B: One additional name for the inode of a.txt.
- E3-C: Two additional names for the inode of a.txt.

The device and inode numbers, link counts and logical
sizes were recorded independently before measurement.

Each configuration was analysed three times with inode
tracking enabled and three times with regular-file
deduplication disabled.

A total of 18 measurements were performed.

## Table 1 - Logical Size Comparison

| Configuration | Hard links | Expected default (B) | Measured default (B) | Expected -n (B) | Measured -n (B) |
| --- | ---: | ---: | ---: | ---: | ---: |
| E3-A | 0 | 5000 | 5000 | 5000 | 5000 |
| E3-B | 1 | 4000 | 4000 | 5000 | 5000 |
| E3-C | 2 | 3000 | 3000 | 5000 | 5000 |

All measured totals matched the independently
calculated expected values.

## Table 2 - Size Inflation

| Configuration | Extra bytes | Inflation |
| --- | ---: | ---: |
| E3-A | 0 | 0.00% |
| E3-B | 1000 | 25.00% |
| E3-C | 2000 | 66.67% |

Inflation was calculated as:

Inflation (%) = (no_dedup - default) / default * 100

![Figure 1 - Effect of hard-link tracking](inode_tracking_comparison.png)

Figure 1 shows that disabling regular-file inode tracking
increases the reported logical size when multiple directory
entries refer to the same inode.

The control configuration produced identical results
in both modes because no hard links were present.

## Correctness Verification

The recorded device and inode pairs confirmed the
expected hard-link relationships.

All measured file and directory counts matched the
fixture definitions.

All 18 measurements completed successfully with
zero traversal errors.

The directory inode tracking mechanism remained enabled
in both modes.

## Limitations

The experiment used small controlled directory trees
on a single Linux filesystem under WSL2.

The reported sizes represent logical file sizes rather
than physical disk allocation.

The experiment evaluates size-accounting correctness,
not the performance cost of inode tracking.

Repeated measurements demonstrate deterministic
results for the selected fixtures.

## Conclusion

The experimental results support H3.

Without hard-link tracking, the reported logical size
was inflated by 25.00% with one additional hard link
and 66.67% with two additional hard links.

RQ3 was answered using actual recorded measurements.

The deviation depends on the logical sizes and number
of additional names referring to shared inodes.