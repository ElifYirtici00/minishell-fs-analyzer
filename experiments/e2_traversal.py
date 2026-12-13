import csv
import os
import platform
import re
import statistics
import subprocess
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RESULTS = ROOT / "experiments" / "results" / "e2"

REPEATS = 5
FILE_SIZE = 1024

CONFIGS = [
    ("F1", 100, 0),
    ("F2", 1000, 0),
    ("F3", 5000, 0),
    ("F4", 10000, 0),
    ("D1", 1000, 1),
    ("D2", 1000, 10),
    ("D3", 1000, 25),
    ("D4", 1000, 50),
]

os.environ["LC_ALL"] = "C"


def run_command(args):
    return subprocess.check_output(
        args, text=True, cwd=ROOT
    ).strip()


def create_tree(root, file_count, depth):
    root.mkdir()
    current = root

    for _ in range(depth):
        current = current / "sub"
        current.mkdir()

    for i in range(file_count):
        path = current / f"file_{i:05d}.txt"

        with path.open("wb") as file:
            file.truncate(FILE_SIZE)


def verify_tree(root, expected_files, expected_dirs):
    files = 0
    directories = 0
    total = 0
    inodes = set()

    for directory, _, names in os.walk(root):
        directories += 1

        for name in names:
            info = (Path(directory) / name).lstat()
            files += 1
            total += info.st_size
            inodes.add((info.st_dev, info.st_ino))

    if (
        files != expected_files
        or directories != expected_dirs
        or len(inodes) != expected_files
        or total != expected_files * FILE_SIZE
    ):
        raise RuntimeError("Fixture verification failed")


def parse_output(output):
    total = int(re.search(r"^Total: (\d+) bytes", output, re.M)[1])
    files = int(re.search(r"^Files: (\d+)$", output, re.M)[1])
    dirs = int(re.search(r"^Directories: (\d+)$", output, re.M)[1])
    errors = int(re.search(r"^Errors: (\d+)$", output, re.M)[1])

    return total, files, dirs, errors


def main():
    RESULTS.mkdir(parents=True, exist_ok=False)

    raw_rows = []
    summary_rows = []

    with tempfile.TemporaryDirectory(prefix="minishell_e2_") as temp:
        temp = Path(temp)
        binary = temp / "mydu"

        subprocess.run(
            [
                "gcc",
                "-Wall",
                "-Wextra",
                "-Wpedantic",
                "-Werror",
                "-Iinclude",
                "src/dir_manager.c",
                "tests/mydu_main.c",
                "-o",
                str(binary),
            ],
            cwd=ROOT,
            check=True,
        )

        cpu_info = Path("/proc/cpuinfo").read_text()
        cpu = re.search(r"model name\s*:\s*(.+)", cpu_info)

        memory = Path("/proc/meminfo").read_text().splitlines()[0]

        environment = [
            f"OS: {platform.platform()}",
            f"CPU: {cpu[1] if cpu else platform.machine()}",
            f"Logical CPUs: {os.cpu_count()}",
            memory,
            f"Filesystem: {run_command(['stat', '-f', '-c', '%T', str(temp)])}",
            f"Compiler: {run_command(['gcc', '--version']).splitlines()[0]}",
            f"Git commit: {run_command(['git', 'rev-parse', 'HEAD'])}",
            f"Python: {platform.python_version()}",
            f"Repeats: {REPEATS}",
            f"File size: {FILE_SIZE} bytes",
            "Mode: default inode tracking",
            "Timer: time.perf_counter_ns",
            "Compilation: no optimization flag",
            "Filesystem cache: not cleared",
            "Files: sparse logical-size fixtures",
            "Timing includes process startup and output capture.",
            "Fixture generation and verification excluded from timing.",
            "Git status:",
            run_command(["git", "status", "--short"]),
        ]

        (RESULTS / "environment.txt").write_text(
            "\n".join(environment) + "\n"
        )

        with (RESULTS / "raw_output.txt").open("w") as log:
            for name, file_count, depth in CONFIGS:
                tree = temp / name
                create_tree(tree, file_count, depth)

                expected_dirs = depth + 1
                expected_total = file_count * FILE_SIZE

                verify_tree(tree, file_count, expected_dirs)

                durations = []

                for repeat in range(1, REPEATS + 1):
                    start = time.perf_counter_ns()

                    result = subprocess.run(
                        [str(binary), str(tree)],
                        capture_output=True,
                        text=True,
                    )

                    end = time.perf_counter_ns()
                    elapsed_ms = (end - start) / 1_000_000

                    log.write(
                        f"\n{name} - Run {repeat}\n"
                        f"Command: {binary} {tree}\n"
                        f"Time: {elapsed_ms:.6f} ms\n"
                        f"Exit status: {result.returncode}\n"
                        f"{result.stdout}{result.stderr}\n"
                    )
                    log.flush()

                    total, files, dirs, errors = parse_output(
                        result.stdout
                    )

                    raw_rows.append([
                        name,
                        repeat,
                        file_count,
                        depth,
                        files,
                        dirs,
                        errors,
                        total,
                        f"{elapsed_ms:.6f}",
                        result.returncode,
                    ])

                    if (
                        result.returncode != 0
                        or total != expected_total
                        or files != file_count
                        or dirs != expected_dirs
                        or errors != 0
                    ):
                        write_raw(raw_rows)
                        raise RuntimeError(
                            f"Unexpected result: {name}, run {repeat}"
                        )

                    durations.append(elapsed_ms)
                    write_raw(raw_rows)

                mean = statistics.mean(durations)
                deviation = statistics.stdev(durations)

                summary_rows.append([
                    name,
                    file_count,
                    depth,
                    expected_dirs,
                    expected_total,
                    REPEATS,
                    f"{mean:.6f}",
                    f"{min(durations):.6f}",
                    f"{max(durations):.6f}",
                    f"{deviation:.6f}",
                    0,
                ])

                print(
                    f"PASS: {name} | "
                    f"Files={file_count} | "
                    f"Depth={depth} | "
                    f"Mean={mean:.3f} ms"
                )

        with (RESULTS / "summary.csv").open("w", newline="") as file:
            writer = csv.writer(file)
            writer.writerow([
                "configuration",
                "files",
                "depth",
                "directories",
                "total_bytes",
                "repeats",
                "mean_ms",
                "min_ms",
                "max_ms",
                "stddev_ms",
                "errors",
            ])
            writer.writerows(summary_rows)

    print(f"\nCompleted: {len(raw_rows)} measurements")
    print(f"Results: {RESULTS}")


def write_raw(rows):
    with (RESULTS / "raw_results.csv").open("w", newline="") as file:
        writer = csv.writer(file)
        writer.writerow([
            "configuration",
            "run",
            "expected_files",
            "depth",
            "actual_files",
            "actual_directories",
            "errors",
            "total_bytes",
            "elapsed_ms",
            "exit_status",
        ])
        writer.writerows(rows)


if __name__ == "__main__":
    main()