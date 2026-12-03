#!/usr/bin/env python3
"""Parse YBY Watch serial boot diagnostics, enforce MVP hardware policy, and emit JSON."""

from __future__ import annotations

import argparse
import datetime as dt
import json
import re
import sys
from pathlib import Path
from typing import Any

DIAG_RE = re.compile(
    r"\[BOOT_DIAG\]\s+([A-Z0-9_]+)\s+\|\s+(OK|FAIL|UNAVAILABLE|DISABLED_BY_POLICY|UNKNOWN)\s+\|\s*(.*)"
)
PSRAM_RE = re.compile(r"\[PSRAM_DIAG\]\s+(.*)")
BOOT_INFO_RE = re.compile(r"\[BOOT_INFO\]\s+(.*)")
KV_RE = re.compile(r"([a-zA-Z0-9_]+)=([^\s]+)")

MANDATORY_PERIPHERALS = (
    "PMU_AXP2101",
    "DISPLAY_ST7789",
    "TOUCH_FT6336",
    "IMU_BMA423",
    "RTC_PCF8563",
    "HAPTIC_DRV2605",
)

POLICY_DISABLED_PERIPHERALS = (
    "LORA_SX1262",
    "GNSS_M10Q",
    "MIC_PDM",
)

STANDBY_PERIPHERALS = ("AUDIO_MAX98357",)

ALL_PERIPHERALS = MANDATORY_PERIPHERALS + STANDBY_PERIPHERALS + POLICY_DISABLED_PERIPHERALS
VALID_STATUSES = ("OK", "FAIL", "UNAVAILABLE", "DISABLED_BY_POLICY")
REQUIRED_POLICY_KEYS = ("lora", "gnss", "wifi", "mic_cont")
CRITICAL_RESET_REASONS = ("PANIC", "TASK_WDT", "INT_WDT", "WDT", "BROWNOUT")

DEFAULT_OUTPUT_PATH = Path(__file__).resolve().parents[1] / "results" / "boot-diag.json"


def parse_boot_log(
    lines: list[str],
    source_label: str = "<stdin>",
    allow_safe_mode: bool = False,
) -> dict[str, Any]:
    found: dict[str, dict[str, str]] = {}
    psram_lines: list[str] = []
    psram_info: dict[str, str] = {}
    boot_info: dict[str, str] = {}

    for raw_line in lines:
        line = raw_line.rstrip("\r\n")
        m_diag = DIAG_RE.search(line)
        if m_diag:
            dev, status, detail = m_diag.group(1), m_diag.group(2), m_diag.group(3).strip()
            found[dev] = {"status": status, "detail": detail}
            continue

        m_psram = PSRAM_RE.search(line)
        if m_psram:
            psram_text = m_psram.group(1).strip()
            psram_lines.append(psram_text)
            for k, v in KV_RE.findall(psram_text):
                psram_info[k] = v
            continue

        m_info = BOOT_INFO_RE.search(line)
        if m_info:
            for k, v in KV_RE.findall(m_info.group(1)):
                boot_info[k] = v

    errors: list[str] = []
    warnings: list[str] = []
    counts = {s: 0 for s in VALID_STATUSES}
    counts["UNKNOWN"] = 0

    if not found:
        errors.append("No [BOOT_DIAG] entries found in log input.")

    missing = [dev for dev in ALL_PERIPHERALS if dev not in found]
    if missing:
        errors.append(f"Missing expected peripherals ({len(missing)}): {', '.join(missing)}")

    unknown_devs = sorted(set(found) - set(ALL_PERIPHERALS))
    if unknown_devs:
        warnings.append(f"Unrecognized [BOOT_DIAG] peripheral names: {', '.join(unknown_devs)}")

    peripherals_report: dict[str, dict[str, Any]] = {}
    for dev in ALL_PERIPHERALS:
        if dev not in found:
            role = (
                "mandatory"
                if dev in MANDATORY_PERIPHERALS
                else ("disabled_by_policy" if dev in POLICY_DISABLED_PERIPHERALS else "standby")
            )
            peripherals_report[dev] = {
                "role": role,
                "status": "MISSING",
                "detail": "Not present in boot log",
                "passed": False,
            }
            continue

        status = found[dev]["status"]
        detail = found[dev]["detail"]
        counts[status if status in counts else "UNKNOWN"] += 1

        if dev in MANDATORY_PERIPHERALS:
            role = "mandatory"
            passed = status == "OK"
            if status == "FAIL":
                errors.append(f"Mandatory peripheral {dev} reported FAIL: {detail}")
            elif status == "DISABLED_BY_POLICY":
                errors.append(
                    f"Policy violation: mandatory peripheral {dev} cannot be DISABLED_BY_POLICY"
                )
            elif status != "OK":
                errors.append(
                    f"Mandatory peripheral {dev} did not pass (status={status}): {detail}"
                )
        elif dev in POLICY_DISABLED_PERIPHERALS:
            role = "disabled_by_policy"
            passed = status == "DISABLED_BY_POLICY"
            if not passed:
                errors.append(
                    f"Policy violation: {dev} must be DISABLED_BY_POLICY, got {status} ({detail})"
                )
        else:
            role = "standby"
            passed = status in ("OK", "UNAVAILABLE")
            if status == "FAIL":
                errors.append(f"Standby peripheral {dev} reported FAIL: {detail}")
            elif status == "DISABLED_BY_POLICY":
                errors.append(
                    f"Policy violation: DISABLED_BY_POLICY is only allowed for "
                    f"{', '.join(POLICY_DISABLED_PERIPHERALS)} (got {dev})"
                )
            elif status == "UNAVAILABLE":
                warnings.append(f"Standby peripheral {dev} is UNAVAILABLE: {detail}")

        peripherals_report[dev] = {
            "role": role,
            "status": status,
            "detail": detail,
            "passed": passed,
        }

    if not boot_info:
        errors.append("Missing mandatory [BOOT_INFO] line in boot log.")
    else:
        boot_mode = boot_info.get("boot_mode", "")
        if boot_mode == "SAFE_MODE":
            msg = "Boot reported SAFE_MODE active."
            if allow_safe_mode:
                warnings.append(msg)
            else:
                errors.append(msg + " Pass --allow-safe-mode only for degraded diagnostics.")
        elif boot_mode != "NORMAL":
            errors.append(
                f"Unexpected or missing boot_mode in [BOOT_INFO]: got '{boot_mode or 'MISSING'}'"
            )

        reset_reason = boot_info.get("reset_reason", "")
        if reset_reason in CRITICAL_RESET_REASONS:
            warnings.append(f"Critical reset_reason observed in [BOOT_INFO]: {reset_reason}")

        for policy_key in REQUIRED_POLICY_KEYS:
            if policy_key not in boot_info:
                errors.append(f"Missing required policy key '{policy_key}' in [BOOT_INFO].")
            elif boot_info[policy_key] != "OFF":
                errors.append(
                    f"Policy violation in [BOOT_INFO]: {policy_key} must be OFF, "
                    f"got {boot_info[policy_key]}"
                )

    if not psram_lines:
        errors.append("Missing mandatory [PSRAM_DIAG] line in boot log.")
    else:
        psram_status = psram_info.get("status", "")
        if psram_status != "OK":
            errors.append(
                f"PSRAM diagnostic did not pass: status={psram_status or 'MISSING'} "
                f"(line: {psram_lines[-1]})"
            )
        else:
            det_str = psram_info.get("detected_bytes", "0")
            try:
                det_bytes = int(det_str)
            except ValueError:
                det_bytes = 0
            if det_bytes <= 0:
                errors.append(
                    f"PSRAM diagnostic reported invalid detected_bytes={det_str}."
                )

    overall_pass = len(errors) == 0 and all(
        peripherals_report[d]["passed"] for d in ALL_PERIPHERALS
    )

    return {
        "schema_version": "1.2",
        "generated_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "source": source_label,
        "overall_status": "PASS" if overall_pass else "FAIL",
        "passed": overall_pass,
        "boot_info": boot_info,
        "psram_info": psram_info,
        "summary": {
            "total_expected": len(ALL_PERIPHERALS),
            "detected": len(found),
            "counts": counts,
            "mandatory_passed": sum(
                1 for d in MANDATORY_PERIPHERALS if peripherals_report[d]["passed"]
            ),
            "mandatory_total": len(MANDATORY_PERIPHERALS),
            "policy_disabled_verified": sum(
                1 for d in POLICY_DISABLED_PERIPHERALS if peripherals_report[d]["passed"]
            ),
            "policy_disabled_total": len(POLICY_DISABLED_PERIPHERALS),
        },
        "psram_diag": psram_lines,
        "peripherals": peripherals_report,
        "warnings": warnings,
        "errors": errors,
    }


def print_report(report: dict[str, Any], output_path: Path) -> None:
    print("=" * 78)
    print("YBY Watch Core v0.1 — Boot Diagnostics Validation Report")
    print("=" * 78)
    print(f"Source        : {report['source']}")
    print(f"Overall Status: {report['overall_status']}")
    summary = report["summary"]
    counts = summary["counts"]
    print(
        f"Peripherals   : {summary['detected']}/{summary['total_expected']} detected | "
        f"OK={counts['OK']} FAIL={counts['FAIL']} "
        f"UNAVAILABLE={counts['UNAVAILABLE']} DISABLED_BY_POLICY={counts['DISABLED_BY_POLICY']}"
    )
    print(
        f"Mandatory     : {summary['mandatory_passed']}/{summary['mandatory_total']} OK | "
        f"Policy OFF: {summary['policy_disabled_verified']}/{summary['policy_disabled_total']}"
    )
    if report.get("boot_info"):
        bi = report["boot_info"]
        print("-" * 78)
        print(
            f"[BOOT_INFO]   : fw={bi.get('fw_version', '?')} "
            f"reset={bi.get('reset_reason', '?')} count={bi.get('reset_count', '?')} "
            f"mode={bi.get('boot_mode', '?')} "
            f"policy(lora={bi.get('lora', '?')},gnss={bi.get('gnss', '?')},"
            f"wifi={bi.get('wifi', '?')},mic_cont={bi.get('mic_cont', '?')})"
        )
    if report["psram_diag"]:
        print("-" * 78)
        for line in report["psram_diag"]:
            print(f"[PSRAM_DIAG]  : {line}")
    print("-" * 78)
    print(f"{'PERIPHERAL':16s} {'ROLE':18s} {'STATUS':18s} {'CHECK':6s} DETAIL")
    print("-" * 78)
    for dev in ALL_PERIPHERALS:
        info = report["peripherals"][dev]
        check = "PASS" if info["passed"] else "FAIL"
        print(
            f"{dev:16s} {info['role']:18s} {info['status']:18s} {check:6s} {info['detail']}"
        )
    print("-" * 78)
    for warn in report["warnings"]:
        print(f"WARN: {warn}")
    for err in report["errors"]:
        print(f"FAIL: {err}", file=sys.stderr)
    print(f"JSON report written to: {output_path}")
    print("=" * 78)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Validate YBY Watch [BOOT_DIAG] serial logs and write JSON report."
    )
    parser.add_argument(
        "logfile",
        nargs="?",
        default="-",
        help="Path to captured serial boot log file (default: read from stdin).",
    )
    parser.add_argument(
        "-o",
        "--output",
        default=str(DEFAULT_OUTPUT_PATH),
        help="Output JSON report path (default: test/results/boot-diag.json).",
    )
    parser.add_argument(
        "--allow-safe-mode",
        action="store_true",
        help="Downgrade boot_mode=SAFE_MODE from error to warning during bench diagnostics.",
    )
    args = parser.parse_args(argv)

    if args.logfile == "-":
        lines = sys.stdin.readlines()
        source_label = "<stdin>"
    else:
        log_path = Path(args.logfile)
        if not log_path.is_file():
            print(f"ERROR: Log file not found: {log_path}", file=sys.stderr)
            return 2
        lines = log_path.read_text(encoding="utf-8", errors="replace").splitlines()
        source_label = str(log_path)

    report = parse_boot_log(
        lines,
        source_label=source_label,
        allow_safe_mode=args.allow_safe_mode,
    )

    output_path = Path(args.output)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    print_report(report, output_path)
    if not report["peripherals"] or report["summary"]["detected"] == 0:
        return 2
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
