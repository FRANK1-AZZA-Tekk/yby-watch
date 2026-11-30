#!/usr/bin/env python3
"""Release metadata, version sync, and watch-v* tag readiness gate for YBY Watch Core."""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

FW_VERSION_RE = re.compile(r'#define\s+YBY_FW_VERSION\s+"([^"]+)"')
PROJECT_VER_RE = re.compile(r'set\s*\(\s*PROJECT_VER\s+"([^"]+)"\s*\)')
SEMVER_RE = re.compile(r"^(\d+\.\d+\.\d+)(?:-([0-9A-Za-z.-]+))?$")
TAG_PREFIX = "watch-v"
POWER_STATES = ("`AWAKE`", "`BODY`", "`LINKED`", "`OFFLINE`", "`SLEEP`")


def extract_fw_version(config_h: Path) -> str | None:
    text = config_h.read_text(encoding="utf-8")
    m = FW_VERSION_RE.search(text)
    return m.group(1) if m else None


def extract_project_ver(cmake_lists: Path) -> str | None:
    text = cmake_lists.read_text(encoding="utf-8")
    m = PROJECT_VER_RE.search(text)
    return m.group(1) if m else None


def is_final_release_tag(tag: str) -> bool:
    if not tag.startswith(TAG_PREFIX):
        return False
    ver = tag[len(TAG_PREFIX) :]
    m = SEMVER_RE.match(ver)
    return bool(m and m.group(2) is None)


def check_physical_evidence_complete(repo_root: Path) -> list[str]:
    issues: list[str] = []

    release_notes = repo_root / "docs" / "release-notes.md"
    if not release_notes.is_file():
        issues.append("docs/release-notes.md missing.")
    else:
        rn_text = release_notes.read_text(encoding="utf-8")
        if re.search(r"Status de valida[cç][aã]o f[ií]sica:.*PENDENTE", rn_text, re.IGNORECASE):
            issues.append(
                "docs/release-notes.md still reports physical validation as PENDENTE."
            )

    bench_tests = repo_root / "docs" / "bench-tests.md"
    if not bench_tests.is_file():
        issues.append("docs/bench-tests.md missing.")
    else:
        bt_text = bench_tests.read_text(encoding="utf-8")
        unchecked = len(re.findall(r"^\s*-\s*\[\s\]", bt_text, re.MULTILINE))
        if unchecked > 0:
            issues.append(
                f"docs/bench-tests.md still has {unchecked} unchecked bench test item(s)."
            )

    power_budget = repo_root / "docs" / "power-budget.md"
    if not power_budget.is_file():
        issues.append("docs/power-budget.md missing.")
    else:
        pb_text = power_budget.read_text(encoding="utf-8")
        if "Aguardando medição em hardware físico" in pb_text:
            issues.append(
                "docs/power-budget.md still states 'Aguardando medição em hardware físico'."
            )
        for state in POWER_STATES:
            m = re.search(
                rf"^\|\s*{re.escape(state)}\s*\|([^|]*)\|",
                pb_text,
                re.MULTILINE,
            )
            if not m or not m.group(1).strip():
                issues.append(
                    f"docs/power-budget.md real measurement row for {state} is empty."
                )

    return issues


def validate_repo(repo_root: Path, tag: str | None = None) -> tuple[bool, list[str]]:
    errors: list[str] = []

    config_h = repo_root / "main" / "yby_config.h"
    cmake_lists = repo_root / "CMakeLists.txt"
    changelog = repo_root / "CHANGELOG.md"
    release_notes = repo_root / "docs" / "release-notes.md"

    fw_ver = extract_fw_version(config_h) if config_h.is_file() else None
    proj_ver = extract_project_ver(cmake_lists) if cmake_lists.is_file() else None

    if not fw_ver:
        errors.append("YBY_FW_VERSION not found in main/yby_config.h.")
    elif not SEMVER_RE.match(fw_ver):
        errors.append(f"YBY_FW_VERSION '{fw_ver}' is not valid SemVer.")

    if not proj_ver:
        errors.append("PROJECT_VER not set in root CMakeLists.txt.")
    elif fw_ver and proj_ver != fw_ver:
        errors.append(
            f"Version mismatch: main/yby_config.h YBY_FW_VERSION='{fw_ver}' "
            f"!= CMakeLists.txt PROJECT_VER='{proj_ver}'."
        )

    expected_tag = f"{TAG_PREFIX}{fw_ver}" if fw_ver else None

    if expected_tag:
        if not changelog.is_file():
            errors.append("CHANGELOG.md not found.")
        else:
            cl_text = changelog.read_text(encoding="utf-8")
            if f"[{expected_tag}]" not in cl_text:
                errors.append(
                    f"CHANGELOG.md does not contain heading entry '[{expected_tag}]'."
                )

        if not release_notes.is_file():
            errors.append("docs/release-notes.md not found.")
        else:
            rn_text = release_notes.read_text(encoding="utf-8")
            if expected_tag not in rn_text:
                errors.append(
                    f"docs/release-notes.md does not reference target tag '{expected_tag}'."
                )

    if tag:
        if not tag.startswith(TAG_PREFIX):
            errors.append(f"Tag '{tag}' must start with '{TAG_PREFIX}'.")
        elif expected_tag and tag != expected_tag:
            errors.append(
                f"Git tag '{tag}' does not match firmware version '{expected_tag}'."
            )

        if is_final_release_tag(tag):
            phys_issues = check_physical_evidence_complete(repo_root)
            for issue in phys_issues:
                errors.append(f"Final tag '{tag}' blocked: {issue}")

    return len(errors) == 0, errors


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Validate YBY Watch version sync across source/CMake/docs and release tag readiness."
    )
    parser.add_argument(
        "--repo-root",
        default=str(Path(__file__).resolve().parents[2]),
        help="Path to yby-watch repository root.",
    )
    parser.add_argument(
        "--tag",
        default=None,
        help="Optional git tag being released (e.g. watch-v0.1.0-alpha or watch-v0.1.0).",
    )
    args = parser.parse_args(argv)

    ok, errors = validate_repo(Path(args.repo_root), tag=args.tag)
    if not ok:
        print("Release consistency check: FAIL", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    tag_info = f" (tag={args.tag})" if args.tag else ""
    print(f"Release consistency check: PASS{tag_info}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
