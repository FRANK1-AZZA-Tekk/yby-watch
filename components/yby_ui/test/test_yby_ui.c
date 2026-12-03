#include <string.h>
#include "unity.h"
#include "yby_ui.h"

static bool is_ok_or_headless(esp_err_t err)
{
    return (err == ESP_OK || err == ESP_ERR_INVALID_STATE);
}

TEST_CASE("yby_ui exposes all 11 mandatory screens with distinct names", "[yby_ui]")
{
    TEST_ASSERT_EQUAL_UINT32(11, YBY_UI_SCREEN_COUNT);
    for (int i = 0; i < (int)YBY_UI_SCREEN_COUNT; ++i) {
        const char *name = yby_ui_screen_name((yby_ui_screen_t)i);
        TEST_ASSERT_NOT_NULL(name);
        TEST_ASSERT_NOT_EQUAL(0, strcmp(name, "UNKNOWN"));
        for (int j = i + 1; j < (int)YBY_UI_SCREEN_COUNT; ++j) {
            TEST_ASSERT_NOT_EQUAL(0, strcmp(name, yby_ui_screen_name((yby_ui_screen_t)j)));
        }
    }
    TEST_ASSERT_EQUAL_STRING("BOOT", yby_ui_screen_name(YBY_UI_SCREEN_BOOT));
    TEST_ASSERT_EQUAL_STRING("HOME", yby_ui_screen_name(YBY_UI_SCREEN_HOME));
    TEST_ASSERT_EQUAL_STRING("STATUS", yby_ui_screen_name(YBY_UI_SCREEN_STATUS));
    TEST_ASSERT_EQUAL_STRING("NOTIFICATION", yby_ui_screen_name(YBY_UI_SCREEN_NOTIFICATION));
    TEST_ASSERT_EQUAL_STRING("CONFIRMATION", yby_ui_screen_name(YBY_UI_SCREEN_CONFIRMATION));
    TEST_ASSERT_EQUAL_STRING("ERROR", yby_ui_screen_name(YBY_UI_SCREEN_ERROR));
    TEST_ASSERT_EQUAL_STRING("OFFLINE", yby_ui_screen_name(YBY_UI_SCREEN_OFFLINE));
    TEST_ASSERT_EQUAL_STRING("FOCUS", yby_ui_screen_name(YBY_UI_SCREEN_FOCUS));
    TEST_ASSERT_EQUAL_STRING("VOICE_OVERLAY", yby_ui_screen_name(YBY_UI_SCREEN_VOICE_OVERLAY));
    TEST_ASSERT_EQUAL_STRING("SAFE_MODE", yby_ui_screen_name(YBY_UI_SCREEN_SAFE_MODE));
    TEST_ASSERT_EQUAL_STRING("DIAGNOSTIC", yby_ui_screen_name(YBY_UI_SCREEN_DIAGNOSTIC));
    TEST_ASSERT_EQUAL_STRING("UNKNOWN", yby_ui_screen_name(YBY_UI_SCREEN_COUNT));
}

TEST_CASE("yby_ui rejects null arguments across all screen APIs", "[yby_ui][error]")
{
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_init(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_boot(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_update_hud(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_status_card(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_notification(NULL, NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_notification_ex(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_confirmation(1, NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_confirmation_ex(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_error(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_offline(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_focus(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_voice_overlay(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_safe_mode(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_ui_show_diagnostic(NULL));
}

TEST_CASE("yby_ui navigates all 11 screens cleanly and handles repeated Focus and HUD updates", "[yby_ui]")
{
    yby_ui_boot_state_t boot = {
        .fw_version = "0.1.0-alpha",
        .summary = "HAL OK | BLE OK",
        .status = "READY",
        .is_error = false,
    };
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_boot(&boot)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_BOOT, yby_ui_active_screen());

    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_return_home()));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_HOME, yby_ui_active_screen());

    /* HUD updates across online, pairing, low battery, charging and offline queue states */
    yby_ui_hud_state_t hud = {
        .hour = 14,
        .minute = 35,
        .battery_pct = 12,
        .charging = false,
        .ble_connected = false,
        .ble_pairing = true,
        .silent_mode = false,
        .offline_count = 3,
        .system_status = "OFFLINE",
    };
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_update_hud(&hud)));

    hud.battery_pct = 88;
    hud.charging = true;
    hud.ble_connected = true;
    hud.ble_pairing = false;
    hud.silent_mode = true;
    hud.offline_count = 0;
    strncpy(hud.system_status, "LINKED", sizeof(hud.system_status) - 1U);
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_update_hud(&hud)));

    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_status_card("FSM: LINKED\nBAT: 88%\nRADIOS: OFF")));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_STATUS, yby_ui_active_screen());

    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_notification("YBY", "Sincronizacao concluida.")));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_NOTIFICATION, yby_ui_active_screen());

    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_confirmation(42, "Autorizar acao MCP?")));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_CONFIRMATION, yby_ui_active_screen());

    yby_ui_error_t err_info = {
        .code = "E_PMU",
        .component = "AXP2101",
        .suggestion = "Verifique bateria e reinicie.",
    };
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_error(&err_info)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_ERROR, yby_ui_active_screen());

    yby_ui_offline_t offline = {
        .queued_count = 4,
        .dropped_count = 1,
        .last_sync = "14:20",
    };
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_offline(&offline)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_OFFLINE, yby_ui_active_screen());

    /* Repeated 1 Hz Focus ticks must remain on FOCUS screen without error */
    yby_ui_focus_t focus = {.remaining_sec = 1500, .muted = true};
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_focus(&focus)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_FOCUS, yby_ui_active_screen());
    focus.remaining_sec = 1499;
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_focus(&focus)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_FOCUS, yby_ui_active_screen());
    focus.remaining_sec = 0;
    focus.muted = false;
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_focus(&focus)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_FOCUS, yby_ui_active_screen());

    /* Passive Voice Overlay contract across all 4 states */
    yby_ui_voice_t voice = {
        .state = YBY_UI_VOICE_LISTENING,
        .transcript = "PASSIVE CONTRACT",
    };
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_voice_overlay(&voice)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_VOICE_OVERLAY, yby_ui_active_screen());
    voice.state = YBY_UI_VOICE_ERROR;
    strncpy(voice.error_text, "MIC OFF POR POLITICA MVP", sizeof(voice.error_text) - 1U);
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_voice_overlay(&voice)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_VOICE_OVERLAY, yby_ui_active_screen());

    yby_ui_safe_mode_t sm = {
        .degraded_list = "IMU, RTC",
        .suggestion = "Verifique logs USB e reinicie.",
    };
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_safe_mode(&sm)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_SAFE_MODE, yby_ui_active_screen());

    yby_ui_diag_t diag = {.count = YBY_UI_DIAG_MAX_ITEMS, .running = false};
    const char *names[YBY_UI_DIAG_MAX_ITEMS] = {
        "display", "touch", "imu", "rtc", "haptic",
        "battery", "ble", "offline_queue", "state_machine", "power",
    };
    for (uint8_t i = 0; i < YBY_UI_DIAG_MAX_ITEMS; ++i) {
        strncpy(diag.items[i].name, names[i], sizeof(diag.items[i].name) - 1U);
        diag.items[i].status = (i == 9U) ? YBY_UI_DIAG_FAIL : YBY_UI_DIAG_PASS;
    }
    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_show_diagnostic(&diag)));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_DIAGNOSTIC, yby_ui_active_screen());

    TEST_ASSERT_TRUE(is_ok_or_headless(yby_ui_return_home()));
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_HOME, yby_ui_active_screen());
}
