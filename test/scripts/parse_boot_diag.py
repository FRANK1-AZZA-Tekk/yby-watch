#!/usr/bin/env python3
"""Parse YBY Watch serial boot diagnostics and verify MVP hardware policy."""

import re
import sys

DIAG_RE = re.compile(r"\[BOOT_DIAG\]\s+(\S+)\s+\|\s+(\S+)\s+\|\s+(.*)")

MUST_BE_DISABLED = {"LORA_SX1262", "GNSS_M10Q", "MIC_PDM"}
EXPECTED_DEVICES = {
    "PMU_AXP2101",
    "DISP_ST7789",
    "TOUCH_FT6336",
    "IMU_BMA423",
    "RTC_PCF8563",
    "HAPTIC_DRV26",
    "AUDIO_MAX98",
    "MIC_PDM",
    "GNSS_M10Q",
    "LORA_SX1262",
}


def main() -> int:
    found: dict[str, tuple[str, str]] = {}
    for line in sys.stdin:
        m = DIAG_RE.search(line)
        if m:
            found[m.group(1)] = (m.group(2), m.group(3).strip())

    if not found:
        print("ERROR: No [BOOT_DIAG] lines found in input.", file=sys.stderr)
        return 2

    errors: list[str] = []
    missing = sorted(EXPECTED_DEVICES - set(found))
    if missing:
        errors.append(f"Missing diagnostic entries: {', '.join(missing)}")

    for dev, (status, detail) in sorted(found.items()):
        print(f"{dev:14s} -> {status:18s} ({detail})")
        if dev in MUST_BE_DISABLED and status != "DISABLED_BY_POLICY":
            errors.append(f"Policy violation: {dev} expected DISABLED_BY_POLICY, got {status}")
        if status == "FAIL":
            errors.append(f"Hardware failure reported by {dev}: {detail}")

    if errors:
        for err in errors:
            print(f"FAIL: {err}", file=sys.stderr)
        return 1

    print("PASS: All 10 peripherals accounted for and MVP policy verified.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
