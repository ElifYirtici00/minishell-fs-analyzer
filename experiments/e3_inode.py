import csv
import hashlib
import os
import platform
import re
import stat
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RESULTS = ROOT / "experiments" / "results" / "e3"

REPEATS = 3

CONFIGS = [
    ("E3-A", 0, 5000),
    ("E3-B", 1, 4000),
    ("E3-C", 2, 3000),
]

os.environ["LC_ALL"] = "C"


def command(args):
    return subprocess.check_output(
        args, cwd=ROOT, text=True
    ).strip()


def write_csv(filename, headers, rows):
    with (RESULTS / filename).open("w", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(headers)
        writer.writerows(rows)


def create_file(path, size):
    with path.open("wb") as file:
        file.truncate(size)


def create_tree(root, links):
    root.mkdir()
    (root / "sub").mkdir()

    create_file(root / "a.txt", 1000)
    create_file(root / "b.txt", 2000)

    extra_files = [
        root / "sub" / "c.txt",
        root / "sub" / "d.txt",
    ]

    for index, path in enumerate(extra_files):
        if index < links:
            os.link(root / "a.txt", path)
        else:
            create_file(path, 1000)


def verify_fixture(root, name, links, expected):
    records = []
    unique_files = {}
    identities = {}
    total = 0

    paths = [
        root / "a.txt",
        root / "b.txt",
        root / "sub" / "c.txt",
        root / "sub" / "d.txt",
    ]

    sizes = [1000, 2000, 1000, 1000]

    for path, expected_size in zip(paths, sizes):
        info = path.lstat()

        if not stat.S_ISREG(info.st_mode):
            raise RuntimeError("Not a regular file")

        if info.st_size != expected_size:
            raise RuntimeError("Incorrect fixture size")

        key = (info.st_dev, info.st_ino)
        relative = str(path.relative_to(root))

        identities[relative] = key
        unique_files[key] = info.st_size
        total += info.st_size

        records.append([
            name,
            relative,
            info.st_dev,
            info.st_ino,
            info.st_nlink,
            info.st_size,
        ])

    source = identities["a.txt"]

    if identities["b.txt"] == source:
        raise RuntimeError("Unexpected shared inode")

    for index, path in enumerate(["sub/c.txt", "sub/d.txt"]):
        same_inode = identities[path] == source

        if same_inode != (index < links):
            raise RuntimeError("Hard-link verification failed")

    if (
        len(unique_files) != 4 - links
        or sum(unique_files.values()) != expected
        or total != 5000
    ):
        raise RuntimeError("Fixture totals are incorrect")

    return records


def parse_output(output):
    total = int(re.search(
        r"^Total: (\d+) bytes", output, re.M
    )[1])

    files = int(re.search(
        r"^Files: (\d+)$", output, re.M
    )[1])

    directories = int(re.search(
        r"^Directories: (\d+)$", output, re.M
    )[1])

    errors = int(re.search(
        r"^Errors: (\d+)$", output, re.M
    )[1])

    return total, files, directories, errors


def main():
    RESULTS.mkdir(parents=True, exist_ok=False)

    inode_rows = []
    raw_rows = []
    summary_rows = []

    with tempfile.TemporaryDirectory(
        prefix="minishell_e3_", dir="/tmp"
    ) as temp:

        temp = Path(temp)
        binary = temp / "mydu"

        build = [
            "gcc", "-Wall", "-Wextra",
            "-Wpedantic", "-Werror",
            "-Iinclude",
            "src/dir_manager.c",
            "tests/mydu_main.c",
            "-o", str(binary),
        ]

        subprocess.run(build, cwd=ROOT, check=True)

        environment = [
            f"OS: {platform.platform()}",
            f"Logical CPUs: {os.cpu_count()}",
            f"Python: {platform.python_version()}",
            f"Compiler: {command(['gcc', '--version']).splitlines()[0]}",
            f"Filesystem: {command(['stat', '-f', '-c', '%T', str(temp)])}",
            f"Git commit: {command(['git', 'rev-parse', 'HEAD'])}",
            f"Repeats per mode: {REPEATS}",
            "Modes: default and -n",
            "Fixture sizes: 1000, 2000, 1000, 1000 bytes",
            "Build: " + " ".join(build),
        ]

        cpu_info = Path("/proc/cpuinfo").read_text()
        cpu = re.search(r"model name\s*:\s*(.+)", cpu_info)

        if cpu:
            environment.append(f"CPU: {cpu[1]}")

        environment.append(
            Path("/proc/meminfo").read_text().splitlines()[0]
        )

        for source in [
            "src/dir_manager.c",
            "include/dir_manager.h",
            "tests/mydu_main.c",
        ]:
            digest = hashlib.sha256(
                (ROOT / source).read_bytes()
            ).hexdigest()

            environment.append(f"SHA256 {source}: {digest}")

        environment.extend([
            "Git status:",
            command(["git", "status", "--short"]),
        ])

        (RESULTS / "environment.txt").write_text(
            "\n".join(environment) + "\n"
        )

        with (RESULTS / "raw_output.txt").open("w") as log:

            for name, links, expected in CONFIGS:
                tree = temp / name

                create_tree(tree, links)

                inode_rows.extend(
                    verify_fixture(tree, name, links, expected)
                )

                write_csv(
                    "inode_records.csv",
                    [
                        "configuration", "path",
                        "device", "inode",
                        "link_count", "size_bytes",
                    ],
                    inode_rows,
                )

                measured = {}

                for mode in ["default", "no_dedup"]:
                    expected_total = (
                        expected if mode == "default" else 5000
                    )

                    for repeat in range(1, REPEATS + 1):
                        args = [str(binary)]

                        if mode == "no_dedup":
                            args.append("-n")

                        args.append(str(tree))

                        result = subprocess.run(
                            args,
                            capture_output=True,
                            text=True,
                        )

                        log.write(
                            f"\n{name} | {mode} | Run {repeat}\n"
                            f"Command: {' '.join(args)}\n"
                            f"Exit status: {result.returncode}\n"
                            f"{result.stdout}{result.stderr}\n"
                        )

                        log.flush()

                        total, files, dirs, errors = parse_output(
                            result.stdout
                        )

                        raw_rows.append([
                            name,
                            links,
                            mode,
                            repeat,
                            expected_total,
                            total,
                            total - expected_total,
                            files,
                            dirs,
                            errors,
                            result.returncode,
                        ])

                        write_csv(
                            "raw_results.csv",
                            [
                                "configuration",
                                "hard_links",
                                "mode",
                                "run",
                                "expected_bytes",
                                "actual_bytes",
                                "difference_bytes",
                                "files",
                                "directories",
                                "errors",
                                "exit_status",
                            ],
                            raw_rows,
                        )

                        if (
                            result.returncode != 0
                            or total != expected_total
                            or files != 4
                            or dirs != 2
                            or errors != 0
                        ):
                            raise RuntimeError(
                                f"Incorrect result: {name}, {mode}"
                            )

                        measured[mode] = total

                default = measured["default"]
                no_dedup = measured["no_dedup"]

                difference = no_dedup - default
                inflation = difference / default * 100

                summary_rows.append([
                    name,
                    links,
                    expected,
                    default,
                    5000,
                    no_dedup,
                    difference,
                    f"{inflation:.4f}",
                    REPEATS,
                    0,
                ])

                print(
                    f"PASS: {name} | "
                    f"Hard links={links} | "
                    f"Default={default} B | "
                    f"-n={no_dedup} B | "
                    f"Inflation={inflation:.2f}%"
                )

        write_csv(
            "summary.csv",
            [
                "configuration",
                "hard_links",
                "expected_default_bytes",
                "actual_default_bytes",
                "expected_no_dedup_bytes",
                "actual_no_dedup_bytes",
                "difference_bytes",
                "inflation_pct",
                "repeats_per_mode",
                "errors",
            ],
            summary_rows,
        )

    print(f"\nCompleted: {len(raw_rows)} measurements")
    print(f"Results: {RESULTS}")


if __name__ == "__main__":
    main()