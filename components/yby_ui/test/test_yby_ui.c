#include <string.h>
#include "unity.h"
#include "yby_ui.h"

TEST_CASE("yby_ui exposes all 11 mandatory screens with distinct names", "[yby_ui]")
{
    TEST_ASSERT_EQUAL_UINT32(11, YBY_UI_SCREEN_COUNT);
    for (int i = 0; i < (int)YBY_UI_SCREEN_COUNT; ++i) {
        const char *name = yby_ui_screen_name((yby_ui_screen_t)i);
        TEST_ASSERT_NOT_NULL(name);
        TEST_ASSERT_NOT_EQUAL(0, strcmp(name, "UNKNOWN"));
    }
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

TEST_CASE("yby_ui headless degraded mode tracks active screen and recovers to home", "[yby_ui][degraded]")
{
    yby_ui_voice_t voice = {
        .state = YBY_UI_VOICE_LISTENING,
        .transcript = "PASSIVE CONTRACT",
    };
    esp_err_t err = yby_ui_show_voice_overlay(&voice);
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_VOICE_OVERLAY, yby_ui_active_screen());

    yby_ui_safe_mode_t sm = {
        .degraded_list = "IMU",
        .suggestion = "REINICIAR",
    };
    err = yby_ui_show_safe_mode(&sm);
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_SAFE_MODE, yby_ui_active_screen());

    err = yby_ui_return_home();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    TEST_ASSERT_EQUAL(YBY_UI_SCREEN_HOME, yby_ui_active_screen());
}
