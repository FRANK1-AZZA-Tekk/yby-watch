#!/usr/bin/env python3
"""Compile-check all YBY Watch Unity test suites with -Wall -Werror using build/compile_commands.json."""

from __future__ import annotations

import json
import os
import pathlib
import shlex
import subprocess
import sys

EXPECTED_COMPONENTS = (
    "yby_hal",
    "yby_offline",
    "yby_power",
    "yby_sense",
    "yby_shell",
    "yby_telemetry",
    "yby_ui",
)


def main() -> int:
    repo_root = pathlib.Path(__file__).resolve().parents[2]
    idf_path_env = os.environ.get("IDF_PATH")
    if not idf_path_env:
        print("ERROR: IDF_PATH is not set in environment.", file=sys.stderr)
        return 2
    idf_path = pathlib.Path(idf_path_env)

    cc_path = repo_root / "build" / "compile_commands.json"
    if not cc_path.is_file():
        print(f"ERROR: {cc_path} not found. Run 'idf.py build' first.", file=sys.stderr)
        return 2

    cc = json.loads(cc_path.read_text(encoding="utf-8"))
    ref = next((e for e in cc if e.get("file", "").endswith("yby_shell.c")), None)
    if ref is None:
        print("ERROR: Could not find yby_shell.c entry in compile_commands.json.", file=sys.stderr)
        return 2

    tokens = shlex.split(ref["command"])
    compiler = tokens[0]
    base_flags: list[str] = []
    i = 1
    while i < len(tokens):
        t = tokens[i]
        if t in ("-c", "-o", "-MD", "-MT", "-MF"):
            i += 2 if t != "-c" else 1
            continue
        if t.endswith(".c"):
            i += 1
            continue
        base_flags.append(t)
        i += 1

    extra_incs = [
        "-DUNITY_INCLUDE_CONFIG_H",
        f"-I{idf_path / 'components' / 'unity' / 'include'}",
        f"-I{idf_path / 'components' / 'unity' / 'unity' / 'src'}",
        f"-I{repo_root / 'components' / 'yby_shell' / 'src'}",
        f"-I{repo_root / 'components' / 'yby_ui' / 'src'}",
        f"-I{repo_root / 'components' / 'yby_hal' / 'src'}",
    ]

    test_files: list[pathlib.Path] = []
    for comp in EXPECTED_COMPONENTS:
        cm = repo_root / "components" / comp / "test" / "CMakeLists.txt"
        tf = repo_root / "components" / comp / "test" / f"test_{comp}.c"
        if not cm.is_file() or not tf.is_file():
            print(f"FAIL: Missing Unity suite files for component '{comp}'", file=sys.stderr)
            return 1
        test_files.append(tf)

    hw_test = repo_root / "test" / "hardware" / "test_yby_core.c"
    if not hw_test.is_file():
        print(f"FAIL: Missing hardware integration suite {hw_test}", file=sys.stderr)
        return 1
    test_files.append(hw_test)

    failures = 0
    for tf in test_files:
        cmd = [compiler, *base_flags, *extra_incs, "-Wall", "-Werror", "-fsyntax-only", str(tf)]
        res = subprocess.run(cmd, capture_output=True, text=True)
        rel = tf.relative_to(repo_root)
        if res.returncode != 0:
            print(f"FAIL: {rel}\n{res.stderr}", file=sys.stderr)
            failures += 1
        else:
            print(f"PASS: {rel}")

    if failures:
        print(f"ERROR: {failures}/{len(test_files)} Unity suites failed compilation.", file=sys.stderr)
        return 1

    print(f"OK: All {len(test_files)}/{len(test_files)} Unity test suites compiled cleanly with -Wall -Werror")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
