#!/usr/bin/env python3
"""Static policy, HAL isolation, UI palette, and Unity suite presence gates for YBY Watch Core."""

from __future__ import annotations

import glob
import re
import sys
from pathlib import Path

HAL_ISOLATED_DIRS = (
    "main",
    "components/yby_power",
    "components/yby_sense",
    "components/yby_shell",
    "components/yby_offline",
    "components/yby_ui",
    "components/yby_telemetry",
)

EXPECTED_UNITY_COMPONENTS = (
    "yby_hal",
    "yby_power",
    "yby_sense",
    "yby_ui",
    "yby_shell",
    "yby_offline",
    "yby_telemetry",
)

ALLOWED_UI_COLORS = {"000000", "FFFFFF", "8A8F98", "3A3F46", "1A1D21", "FF3B30"}

REQUIRED_CONFIG_MACROS = {
    "YBY_POLICY_LORA_ENABLED": "0",
    "YBY_POLICY_GNSS_ENABLED": "0",
    "YBY_POLICY_WIFI_ENABLED": "0",
    "YBY_POLICY_MIC_CONTINUOUS": "0",
    "YBY_POLICY_REQUIRE_MCP_CONFIRM": "1",
}

REQUIRED_SDKCONFIG_LINES = (
    "CONFIG_ESP_WIFI_ENABLED=n",
    "CONFIG_BT_NIMBLE_SM_SC_ONLY=1",
    "CONFIG_BT_NIMBLE_SM_LEGACY=n",
    "CONFIG_ESP_TASK_WDT_EN=y",
    "CONFIG_ESP_TASK_WDT_TIMEOUT_S=5",
    # P0.4 Layer 1 IRAM/DIRAM optimization (strictly approved 8 flags)
    "CONFIG_COMPILER_OPTIMIZATION_SIZE=y",
    "CONFIG_FREERTOS_PLACE_FUNCTIONS_INTO_FLASH=y",
    "CONFIG_RINGBUF_PLACE_FUNCTIONS_INTO_FLASH=y",
    "CONFIG_BT_NIMBLE_ROLE_CENTRAL=n",
    "CONFIG_BT_NIMBLE_ROLE_OBSERVER=n",
    "CONFIG_BT_CTRL_BLE_SCAN_DUPL=n",
    "CONFIG_SPI_SLAVE_ISR_IN_IRAM=n",
    "CONFIG_ESP_EVENT_POST_FROM_IRAM_ISR=n",
)

FORBIDDEN_SDKCONFIG_LINES = (
    # Layer 2 forbidden until explicitly approved (must keep SPI Master ISR and heap/tlsf in IRAM)
    "CONFIG_SPI_MASTER_ISR_IN_IRAM=n",
    "CONFIG_HEAP_PLACE_FUNCTION_INTO_FLASH=y",
)

GPIO_CALL_RE = re.compile(r"\b(?:rtc_)?gpio_[a-z0-9_]+\s*\(")
GPIO_INC_RE = re.compile(r'#\s*include\s*[<"]driver/(?:gpio|rtc_io)\.h[>"]')


def check_hal_isolation(repo_root: Path) -> list[str]:
    errors: list[str] = []
    for rel_dir in HAL_ISOLATED_DIRS:
        base = repo_root / rel_dir
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if path.suffix not in (".c", ".h") or not path.is_file():
                continue
            rel = path.relative_to(repo_root)
            for lineno, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                # Strip single-line // comments before matching calls
                code_part = line.split("//", 1)[0]
                if GPIO_CALL_RE.search(code_part):
                    errors.append(f"HAL isolation violation ({rel}:{lineno}): direct gpio/rtc_gpio call")
                if GPIO_INC_RE.search(code_part):
                    errors.append(f"HAL isolation violation ({rel}:{lineno}): direct driver/gpio or rtc_io include")
    return errors


def check_mvp_policy_macros(repo_root: Path) -> list[str]:
    errors: list[str] = []
    cfg_path = repo_root / "main" / "yby_config.h"
    if not cfg_path.is_file():
        return ["main/yby_config.h not found"]
    text = cfg_path.read_text(encoding="utf-8")

    for macro, expected in REQUIRED_CONFIG_MACROS.items():
        m = re.search(rf"^\s*#define\s+{re.escape(macro)}\s+([0-9]+)", text, re.MULTILINE)
        if not m:
            errors.append(f"Missing policy macro {macro} in main/yby_config.h")
        elif m.group(1) != expected:
            errors.append(f"Policy violation: {macro}={m.group(1)} (expected {expected})")

    m_chg = re.search(r"^\s*#define\s+YBY_PMU_CHARGE_CURRENT_MA\s+([0-9]+)", text, re.MULTILINE)
    if not m_chg:
        errors.append("Missing YBY_PMU_CHARGE_CURRENT_MA in main/yby_config.h")
    else:
        ma = int(m_chg.group(1))
        if ma <= 0 or ma > 125:
            errors.append(f"Safety violation: YBY_PMU_CHARGE_CURRENT_MA={ma}mA exceeds 125mA ceiling")

    return errors


def check_sdkconfig_defaults(repo_root: Path) -> list[str]:
    errors: list[str] = []
    sdk_path = repo_root / "sdkconfig.defaults"
    if not sdk_path.is_file():
        return ["sdkconfig.defaults not found"]
    lines = {ln.strip() for ln in sdk_path.read_text(encoding="utf-8").splitlines() if ln.strip() and not ln.strip().startswith("#")}
    for req in REQUIRED_SDKCONFIG_LINES:
        if req not in lines:
            errors.append(f"Missing required sdkconfig.defaults policy setting: {req}")
    for forb in FORBIDDEN_SDKCONFIG_LINES:
        if forb in lines:
            errors.append(f"Forbidden Layer-2 sdkconfig.defaults setting present: {forb}")
    return errors


def check_ui_palette(repo_root: Path) -> list[str]:
    errors: list[str] = []
    for path_str in sorted(glob.glob(str(repo_root / "components/yby_ui/src/*.[ch]"))):
        path = Path(path_str)
        rel = path.relative_to(repo_root)
        for lineno, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for m in re.finditer(r"0x([0-9A-Fa-f]{6})U?", line):
                col = m.group(1).upper()
                if col not in ALLOWED_UI_COLORS:
                    errors.append(f"UI palette violation ({rel}:{lineno}): disallowed color 0x{col}")
    return errors


def check_unity_suites_present(repo_root: Path) -> list[str]:
    errors: list[str] = []
    for comp in EXPECTED_UNITY_COMPONENTS:
        cm = repo_root / "components" / comp / "test" / "CMakeLists.txt"
        tf = repo_root / "components" / comp / "test" / f"test_{comp}.c"
        if not cm.is_file():
            errors.append(f"Missing Unity CMakeLists.txt for {comp}")
        if not tf.is_file():
            errors.append(f"Missing Unity test file for {comp}")
    hw = repo_root / "test" / "hardware" / "test_yby_core.c"
    if not hw.is_file():
        errors.append("Missing hardware Unity integration test test/hardware/test_yby_core.c")
    return errors


def main() -> int:
    repo_root = Path(__file__).resolve().parents[2]
    all_errors: list[str] = []
    all_errors.extend(check_hal_isolation(repo_root))
    all_errors.extend(check_mvp_policy_macros(repo_root))
    all_errors.extend(check_sdkconfig_defaults(repo_root))
    all_errors.extend(check_ui_palette(repo_root))
    all_errors.extend(check_unity_suites_present(repo_root))

    if all_errors:
        print("Static policy & isolation gates: FAIL", file=sys.stderr)
        for err in all_errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print("Static policy & isolation gates: PASS (HAL, MVP policy, sdkconfig, 6-color UI, 7+1 Unity suites)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
