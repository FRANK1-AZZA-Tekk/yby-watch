#!/usr/bin/env python3
"""Unit tests for test/scripts/parse_boot_diag.py."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import parse_boot_diag  # noqa: E402


SAMPLE_PASS_LOG = """\
I (320) yby_boot: [PSRAM_DIAG] enabled=yes mode=QSPI detected_bytes=8388608 status=OK
I (405) yby_boot: [BOOT_INFO] fw_version=0.1.0-alpha idf_ver=v5.4.1 reset_reason=POWERON reset_count=3 lora=OFF gnss=OFF wifi=OFF mic_cont=OFF boot_mode=NORMAL
I (410) yby_boot: [BOOT_DIAG] PMU_AXP2101    | OK                 | AXP2101 chip_id=0x4A Vbat=3920mV
I (415) yby_boot: [BOOT_DIAG] DISPLAY_ST7789 | OK                 | ST7789V3 240x240 SPI2+LEDC ready
I (420) yby_boot: [BOOT_DIAG] TOUCH_FT6336   | OK                 | FT6336U I2C1(0x38) chip_id=0x64
I (425) yby_boot: [BOOT_DIAG] IMU_BMA423     | OK                 | BMA423 I2C0(0x19) chip_id=0x13
I (430) yby_boot: [BOOT_DIAG] RTC_PCF8563    | OK                 | PCF8563 I2C0(0x51) 2026-11-30 21:30:00
I (435) yby_boot: [BOOT_DIAG] HAPTIC_DRV2605 | OK                 | DRV2605L I2C0(0x5A) status=0xE0
I (440) yby_boot: [BOOT_DIAG] AUDIO_MAX98357 | OK                 | MAX98357A standby (I2S idle)
I (445) yby_boot: [BOOT_DIAG] MIC_PDM        | DISABLED_BY_POLICY | PDM mic disabled in MVP
I (450) yby_boot: [BOOT_DIAG] GNSS_M10Q      | DISABLED_BY_POLICY | GNSS M10Q disabled in MVP
I (455) yby_boot: [BOOT_DIAG] LORA_SX1262    | DISABLED_BY_POLICY | SX1262 disabled in MVP (ALDO4=OFF)
"""


class ParseBootDiagTests(unittest.TestCase):
    def test_pass_log_returns_zero_and_writes_json(self) -> None:
        with tempfile.TemporaryDirectory() as tmpdir:
            log_file = Path(tmpdir) / "boot.log"
            out_json = Path(tmpdir) / "results" / "boot-diag.json"
            log_file.write_text(SAMPLE_PASS_LOG, encoding="utf-8")

            rc = parse_boot_diag.main([str(log_file), "--output", str(out_json)])
            self.assertEqual(rc, 0)
            self.assertTrue(out_json.is_file())

            data = json.loads(out_json.read_text(encoding="utf-8"))
            self.assertTrue(data["passed"])
            self.assertEqual(data["overall_status"], "PASS")
            self.assertEqual(data["summary"]["mandatory_passed"], 6)
            self.assertEqual(data["summary"]["policy_disabled_verified"], 3)
            self.assertEqual(data["summary"]["counts"]["OK"], 7)
            self.assertEqual(data["summary"]["counts"]["DISABLED_BY_POLICY"], 3)
            self.assertEqual(len(data["psram_diag"]), 1)
            self.assertEqual(data["boot_info"]["fw_version"], "0.1.0-alpha")
            self.assertEqual(data["boot_info"]["reset_reason"], "POWERON")
            self.assertEqual(data["boot_info"]["reset_count"], "3")
            self.assertEqual(data["boot_info"]["boot_mode"], "NORMAL")

    def test_boot_info_safe_mode_and_policy_violation(self) -> None:
        safe_log = SAMPLE_PASS_LOG.replace("boot_mode=NORMAL", "boot_mode=SAFE_MODE")

        # SAFE_MODE fails acceptance by default
        report_strict = parse_boot_diag.parse_boot_log(safe_log.splitlines(), "test")
        self.assertFalse(report_strict["passed"])
        self.assertEqual(report_strict["boot_info"]["boot_mode"], "SAFE_MODE")
        self.assertTrue(any("SAFE_MODE" in e for e in report_strict["errors"]))

        # SAFE_MODE can be downgraded to warning with explicit allow_safe_mode=True
        report_allowed = parse_boot_diag.parse_boot_log(
            safe_log.splitlines(), "test", allow_safe_mode=True
        )
        self.assertTrue(report_allowed["passed"])
        self.assertTrue(any("SAFE_MODE" in w for w in report_allowed["warnings"]))

        bad_wifi_log = SAMPLE_PASS_LOG.replace("wifi=OFF", "wifi=ON")
        report_wifi = parse_boot_diag.parse_boot_log(bad_wifi_log.splitlines(), "test")
        self.assertFalse(report_wifi["passed"])
        self.assertTrue(any("wifi" in e for e in report_wifi["errors"]))

    def test_missing_boot_info_or_policy_key_fails(self) -> None:
        no_info = [ln for ln in SAMPLE_PASS_LOG.splitlines() if "[BOOT_INFO]" not in ln]
        report = parse_boot_diag.parse_boot_log(no_info, "test")
        self.assertFalse(report["passed"])
        self.assertTrue(any("[BOOT_INFO]" in e for e in report["errors"]))

        missing_key = SAMPLE_PASS_LOG.replace("mic_cont=OFF ", "")
        report_key = parse_boot_diag.parse_boot_log(missing_key.splitlines(), "test")
        self.assertFalse(report_key["passed"])
        self.assertTrue(any("mic_cont" in e for e in report_key["errors"]))

    def test_psram_missing_or_fail_blocks_pass(self) -> None:
        no_psram = [ln for ln in SAMPLE_PASS_LOG.splitlines() if "[PSRAM_DIAG]" not in ln]
        report_missing = parse_boot_diag.parse_boot_log(no_psram, "test")
        self.assertFalse(report_missing["passed"])
        self.assertTrue(any("[PSRAM_DIAG]" in e for e in report_missing["errors"]))

        failed_psram = SAMPLE_PASS_LOG.replace(
            "detected_bytes=8388608 status=OK",
            "detected_bytes=0 status=FAIL",
        )
        report_fail = parse_boot_diag.parse_boot_log(failed_psram.splitlines(), "test")
        self.assertFalse(report_fail["passed"])
        self.assertTrue(any("PSRAM" in e for e in report_fail["errors"]))

    def test_critical_reset_reason_warns_and_standby_audio_semantics(self) -> None:
        wdt_log = SAMPLE_PASS_LOG.replace("reset_reason=POWERON", "reset_reason=TASK_WDT")
        report_wdt = parse_boot_diag.parse_boot_log(wdt_log.splitlines(), "test")
        self.assertTrue(report_wdt["passed"])
        self.assertTrue(any("TASK_WDT" in w for w in report_wdt["warnings"]))

        unavail_audio = SAMPLE_PASS_LOG.replace(
            "AUDIO_MAX98357 | OK",
            "AUDIO_MAX98357 | UNAVAILABLE",
        )
        report_unavail = parse_boot_diag.parse_boot_log(unavail_audio.splitlines(), "test")
        self.assertTrue(report_unavail["passed"])
        self.assertTrue(any("AUDIO_MAX98357" in w for w in report_unavail["warnings"]))

        fail_audio = SAMPLE_PASS_LOG.replace(
            "AUDIO_MAX98357 | OK",
            "AUDIO_MAX98357 | FAIL",
        )
        report_fail = parse_boot_diag.parse_boot_log(fail_audio.splitlines(), "test")
        self.assertFalse(report_fail["passed"])
        self.assertTrue(any("AUDIO_MAX98357" in e for e in report_fail["errors"]))

    def test_mandatory_fail_blocks_pass(self) -> None:
        bad_log = SAMPLE_PASS_LOG.replace(
            "TOUCH_FT6336   | OK",
            "TOUCH_FT6336   | FAIL",
        )
        report = parse_boot_diag.parse_boot_log(bad_log.splitlines(), "test")
        self.assertFalse(report["passed"])
        self.assertEqual(report["peripherals"]["TOUCH_FT6336"]["status"], "FAIL")
        self.assertTrue(any("TOUCH_FT6336" in e for e in report["errors"]))

    def test_policy_violation_on_lora_fails(self) -> None:
        bad_log = SAMPLE_PASS_LOG.replace(
            "LORA_SX1262    | DISABLED_BY_POLICY",
            "LORA_SX1262    | OK",
        )
        report = parse_boot_diag.parse_boot_log(bad_log.splitlines(), "test")
        self.assertFalse(report["passed"])
        self.assertTrue(any("LORA_SX1262" in e for e in report["errors"]))

    def test_disabled_by_policy_rejected_on_mandatory_peripheral(self) -> None:
        bad_log = SAMPLE_PASS_LOG.replace(
            "IMU_BMA423     | OK",
            "IMU_BMA423     | DISABLED_BY_POLICY",
        )
        report = parse_boot_diag.parse_boot_log(bad_log.splitlines(), "test")
        self.assertFalse(report["passed"])
        self.assertTrue(any("IMU_BMA423" in e for e in report["errors"]))

    def test_missing_peripheral_fails(self) -> None:
        lines = [ln for ln in SAMPLE_PASS_LOG.splitlines() if "RTC_PCF8563" not in ln]
        report = parse_boot_diag.parse_boot_log(lines, "test")
        self.assertFalse(report["passed"])
        self.assertEqual(report["peripherals"]["RTC_PCF8563"]["status"], "MISSING")

    def test_empty_log_returns_error_code_2(self) -> None:
        with tempfile.TemporaryDirectory() as tmpdir:
            log_file = Path(tmpdir) / "empty.log"
            out_json = Path(tmpdir) / "boot-diag.json"
            log_file.write_text("no diag lines here\n", encoding="utf-8")
            rc = parse_boot_diag.main([str(log_file), "--output", str(out_json)])
            self.assertEqual(rc, 2)

    def test_cli_stdin_and_allow_safe_mode_flag(self) -> None:
        import io
        from unittest import mock

        safe_log = SAMPLE_PASS_LOG.replace("boot_mode=NORMAL", "boot_mode=SAFE_MODE")
        with tempfile.TemporaryDirectory() as tmpdir:
            out_strict = Path(tmpdir) / "strict.json"
            out_allowed = Path(tmpdir) / "allowed.json"

            with mock.patch("sys.stdin", io.StringIO(safe_log)):
                rc_strict = parse_boot_diag.main(["-", "--output", str(out_strict)])
            self.assertEqual(rc_strict, 1)

            with mock.patch("sys.stdin", io.StringIO(safe_log)):
                rc_allowed = parse_boot_diag.main(
                    ["-", "--allow-safe-mode", "--output", str(out_allowed)]
                )
            self.assertEqual(rc_allowed, 0)
            payload = json.loads(out_allowed.read_text(encoding="utf-8"))
            self.assertTrue(payload["passed"])
            self.assertEqual(payload["source"], "<stdin>")


if __name__ == "__main__":
    unittest.main()
