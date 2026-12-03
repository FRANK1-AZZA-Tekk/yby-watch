#!/usr/bin/env python3
"""Unit tests for test/scripts/check_release_consistency.py."""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_release_consistency as crc  # noqa: E402


def _write_minimal_repo(
    root: Path,
    fw_ver: str = "0.1.0-alpha",
    proj_ver: str = "0.1.0-alpha",
    pending_rn: bool = True,
    unchecked_bench: bool = True,
    empty_power: bool = True,
) -> None:
    (root / "main").mkdir(parents=True, exist_ok=True)
    (root / "docs").mkdir(parents=True, exist_ok=True)

    (root / "main" / "yby_config.h").write_text(
        f'#define YBY_FW_VERSION "{fw_ver}"\n', encoding="utf-8"
    )
    (root / "CMakeLists.txt").write_text(
        f'set(PROJECT_VER "{proj_ver}")\nproject(yby-watch)\n', encoding="utf-8"
    )
    (root / "CHANGELOG.md").write_text(
        f"## [watch-v{fw_ver}] — Notes\n", encoding="utf-8"
    )
    rn_status = (
        "**PENDENTE — aguardando hardware**"
        if pending_rn
        else "**VALIDADO — 11/11 testes aprovados**"
    )
    (root / "docs" / "release-notes.md").write_text(
        f"# Release Notes — `watch-v{fw_ver}`\n"
        f"- **Status de validação física:** {rn_status}\n",
        encoding="utf-8",
    )
    bench_line = "- [ ] Teste 1" if unchecked_bench else "- [x] Teste 1"
    (root / "docs" / "bench-tests.md").write_text(bench_line + "\n", encoding="utf-8")

    if empty_power:
        pb = (
            "> **Status:** `Aguardando medição em hardware físico`.\n"
            "| Estado | Corrente média |\n|---|---|\n"
            "| `AWAKE` | |\n| `BODY` | |\n| `LINKED` | |\n| `OFFLINE` | |\n| `SLEEP` | |\n"
        )
    else:
        pb = (
            "> **Status:** `Medições reais concluídas via PPK2`.\n"
            "| Estado | Corrente média |\n|---|---|\n"
            "| `AWAKE` | 85 mA |\n| `BODY` | 3.1 mA |\n| `LINKED` | 92 mA |\n"
            "| `OFFLINE` | 80 mA |\n| `SLEEP` | 1.9 mA |\n"
        )
    (root / "docs" / "power-budget.md").write_text(pb, encoding="utf-8")


class CheckReleaseConsistencyTests(unittest.TestCase):
    def test_real_repository_passes_without_tag_and_with_alpha_tag(self) -> None:
        repo_root = Path(__file__).resolve().parents[2]
        ok, errs = crc.validate_repo(repo_root)
        self.assertTrue(ok, f"Unexpected errors: {errs}")

        ok_tag, errs_tag = crc.validate_repo(repo_root, tag="watch-v0.1.0-alpha")
        self.assertTrue(ok_tag, f"Unexpected errors: {errs_tag}")

    def test_version_mismatch_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            _write_minimal_repo(root, fw_ver="0.1.0-alpha", proj_ver="0.1.0")
            ok, errs = crc.validate_repo(root)
            self.assertFalse(ok)
            self.assertTrue(any("mismatch" in e.lower() for e in errs))

    def test_tag_mismatch_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            _write_minimal_repo(root, fw_ver="0.1.0-alpha", proj_ver="0.1.0-alpha")
            ok, errs = crc.validate_repo(root, tag="watch-v0.2.0-alpha")
            self.assertFalse(ok)
            self.assertTrue(any("does not match" in e for e in errs))

    def test_final_tag_blocked_when_physical_validation_pending(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            _write_minimal_repo(
                root,
                fw_ver="0.1.0",
                proj_ver="0.1.0",
                pending_rn=True,
                unchecked_bench=True,
                empty_power=True,
            )
            ok, errs = crc.validate_repo(root, tag="watch-v0.1.0")
            self.assertFalse(ok)
            self.assertTrue(any("PENDENTE" in e for e in errs))
            self.assertTrue(any("unchecked" in e for e in errs))
            self.assertTrue(any("power-budget" in e for e in errs))

    def test_final_tag_passes_when_physical_evidence_complete(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            _write_minimal_repo(
                root,
                fw_ver="0.1.0",
                proj_ver="0.1.0",
                pending_rn=False,
                unchecked_bench=False,
                empty_power=False,
            )
            ok, errs = crc.validate_repo(root, tag="watch-v0.1.0")
            self.assertTrue(ok, f"Unexpected errors: {errs}")


if __name__ == "__main__":
    unittest.main()
