#ifndef YBY_CONFIG_H
#define YBY_CONFIG_H

#include <stdint.h>

/* Firmware identity */
#define YBY_FW_NAME                  "YBY Watch Core"
#define YBY_FW_VERSION               "0.1.0-alpha"
#define YBY_BOARD_NAME               "LilyGO T-Watch S3 Plus LoRa (SX1262)"
#define YBY_BLE_DEVICE_NAME          "YBY-Watch"

/* Critical MVP policy guards — DO NOT enable in Core v0.1 */
#define YBY_POLICY_LORA_ENABLED      0
#define YBY_POLICY_GNSS_ENABLED      0
#define YBY_POLICY_WIFI_ENABLED      0
#define YBY_POLICY_MIC_CONTINUOUS    0
#define YBY_POLICY_REQUIRE_MCP_CONFIRM 1

/* FreeRTOS task priorities (Rule #14: never use max priority; stay in 2..5) */
#define YBY_TASK_PRIO_SHELL          5
#define YBY_TASK_PRIO_POWER          4
#define YBY_TASK_PRIO_SENSE          4
#define YBY_TASK_PRIO_UI             3
#define YBY_TASK_PRIO_OFFLINE        2

/* FreeRTOS task stacks (bytes) */
#define YBY_TASK_STACK_SHELL         6144
#define YBY_TASK_STACK_POWER         4096
#define YBY_TASK_STACK_SENSE         4096
#define YBY_TASK_STACK_UI            6144

/* Queue sizes */
#define YBY_SHELL_EVENT_QUEUE_LEN    32
#define YBY_OFFLINE_QUEUE_CAPACITY   64

/* Power & display timeouts (ms) */
#define YBY_SCREEN_TIMEOUT_MS        15000U
#define YBY_SLEEP_TIMEOUT_MS         600000U
#define YBY_BLE_CONN_TIMEOUT_MS      300000U
#define YBY_BLE_PAIRING_WINDOW_MS    60000U
#define YBY_POWER_POLL_MS            5000U
#define YBY_DEFAULT_BRIGHTNESS_PCT   65U

/* Gesture debounce & tunable BMA423 thresholds (calibrate in docs/gesture-calibration.md) */
#define YBY_SENSE_SAMPLE_PERIOD_MS   50U     /* 20 Hz polling */
#define YBY_GESTURE_DEBOUNCE_MS      700U
#define YBY_SENSE_MOTION_DELTA_MG    120     /* Sum |dx|+|dy|+|dz| to count as movement */
#define YBY_SENSE_RAISE_Z_MIN_MG     550     /* Minimum Z axis (mg) when facing viewer */
#define YBY_SENSE_RAISE_DELTA_Z_MG   350     /* Minimum delta-Z step for wrist raise */
#define YBY_SENSE_TWIST_DELTA_X_MG   700     /* Minimum |dx| step for wrist twist */
#define YBY_SENSE_TAP_PEAK_MG        1650    /* Minimum |dz| impulse for tap */
#define YBY_SENSE_DOUBLE_TAP_MIN_MS  80U     /* Min gap between 1st and 2nd tap */
#define YBY_SENSE_DOUBLE_TAP_MAX_MS  450U    /* Max gap between 1st and 2nd tap */
#define YBY_INACTIVITY_THRESHOLD_MS  120000U /* 2 min without motion -> INACTIVITY */
#define YBY_SLEEP_DETECTION_MS       900000U /* 15 min without motion -> SLEEP_DETECTED */

/* Safe AXP2101 charging current ceiling (LilyGO warning: < 130 mA) */
#define YBY_PMU_CHARGE_CURRENT_MA    125U

#endif /* YBY_CONFIG_H */
