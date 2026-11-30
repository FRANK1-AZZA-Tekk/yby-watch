#ifndef YBY_DIAG_H
#define YBY_DIAG_H

#include <stddef.h>

#include "esp_err.h"
#include "yby_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Safe serial & UI diagnostic mode for YBY Watch Core v0.1.
 * Allowed commands (case-insensitive, optional "test " prefix):
 *   display | touch | imu | rtc | haptic | battery | ble |
 *   offline queue (or offline_queue) | state machine (or state_machine) |
 *   power | all
 *
 * Emits structured lines:
 *   [YBY_TEST] NAME=<name> STATUS=<PASS|FAIL> DETAIL=<...>
 *
 * Never executes sensitive actions and never enables LoRa, GNSS, Wi-Fi, or PDM mic.
 */
esp_err_t yby_diag_run_command(const char *cmd, char *out_summary, size_t out_len);
void yby_diag_run_all(char *out_summary, size_t out_len);
void yby_diag_init_ui_snapshot(yby_ui_diag_t *out_diag);
bool yby_diag_run_all_ui(yby_ui_diag_t *out_diag, char *out_summary, size_t out_len);

#ifdef __cplusplus
}
#endif

#endif /* YBY_DIAG_H */
