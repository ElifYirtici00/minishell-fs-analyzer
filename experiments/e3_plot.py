import csv
from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt

RESULTS = Path(__file__).resolve().parent / "results" / "e3"

with (RESULTS / "summary.csv").open() as file:
    rows = list(csv.DictReader(file))

labels = [
    f"{row['configuration']}\n"
    f"{row['hard_links']} hard link(s)"
    for row in rows
]

default = [
    int(row["actual_default_bytes"])
    for row in rows
]

no_dedup = [
    int(row["actual_no_dedup_bytes"])
    for row in rows
]

positions = list(range(len(rows)))
width = 0.35

fig, ax = plt.subplots(figsize=(9, 5))

bars1 = ax.bar(
    [x - width / 2 for x in positions],
    default,
    width,
    label="Inode tracking enabled",
)

bars2 = ax.bar(
    [x + width / 2 for x in positions],
    no_dedup,
    width,
    label="Inode tracking disabled (-n)",
)

ax.bar_label(bars1, padding=3)
ax.bar_label(bars2, padding=3)

ax.set_xticks(positions)
ax.set_xticklabels(labels)

ax.set_title("E3 - Effect of Hard Link Tracking")
ax.set_xlabel("Test configuration")
ax.set_ylabel("Total logical size (bytes)")
ax.set_ylim(0, max(default + no_dedup) * 1.25)

ax.legend()
ax.grid(axis="y", linestyle="--", alpha=0.3)

fig.tight_layout()

fig.savefig(
    RESULTS / "inode_tracking_comparison.png",
    dpi=300,
)

plt.close(fig)

print("Created: inode_tracking_comparison.png")