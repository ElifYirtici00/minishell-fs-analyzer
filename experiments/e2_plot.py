import csv
from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parent
RESULTS = ROOT / "results" / "e2"

with (RESULTS / "summary.csv").open() as file:
    rows = list(csv.DictReader(file))


def create_chart(data, x_key, x_label, title, filename):
    data = sorted(data, key=lambda row: int(row[x_key]))

    x = [int(row[x_key]) for row in data]
    y = [float(row["mean_ms"]) for row in data]
    errors = [float(row["stddev_ms"]) for row in data]

    fig, ax = plt.subplots(figsize=(9, 5))

    ax.errorbar(
        x,
        y,
        yerr=errors,
        marker="o",
        linewidth=2,
        capsize=4,
        color="#2563eb",
    )

    for xi, yi in zip(x, y):
        ax.annotate(
            f"{yi:.2f}",
            (xi, yi),
            xytext=(0, 12),
            textcoords="offset points",
            ha="center",
        )

    ax.set_title(title)
    ax.set_xlabel(x_label)
    ax.set_ylabel("Mean execution time (ms)")
    ax.set_ylim(bottom=0)
    ax.margins(y=0.18)
    ax.grid(True, linestyle="--", alpha=0.4)

    fig.tight_layout()
    fig.savefig(RESULTS / filename, dpi=300)
    plt.close(fig)

    print(f"Created: {filename}")


file_rows = [
    row for row in rows
    if row["configuration"].startswith("F")
]

depth_rows = [
    row for row in rows
    if row["configuration"].startswith("D")
    or row["configuration"] == "F2"
]

create_chart(
    file_rows,
    "files",
    "Number of files",
    "E2 - Effect of File Count on Traversal Time",
    "file_count_vs_time.png",
)

create_chart(
    depth_rows,
    "depth",
    "Directory depth",
    "E2 - Effect of Directory Depth on Traversal Time",
    "depth_vs_time.png",
)