#include <string.h>
#include "unity.h"
#include "yby_offline.h"

static esp_err_t mock_tx_fail(const yby_offline_event_t *evt, void *ctx)
{
    (void)evt;
    (void)ctx;
    return ESP_FAIL;
}

static esp_err_t mock_tx_ok(const yby_offline_event_t *evt, void *ctx)
{
    (void)evt;
    uint32_t *counter = (uint32_t *)ctx;
    if (counter != NULL) {
        (*counter)++;
    }
    return ESP_OK;
}

static esp_err_t mock_tx_fail_after_one(const yby_offline_event_t *evt, void *ctx)
{
    (void)evt;
    uint32_t *counter = (uint32_t *)ctx;
    if (counter != NULL && *counter == 0) {
        (*counter)++;
        return ESP_OK;
    }
    return ESP_FAIL;
}

TEST_CASE("yby_offline rejects invalid arguments and evaluates deterministic alarm", "[yby_offline]")
{
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_offline_init(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_offline_get_stats(NULL));

    yby_local_alarm_t alarm = {
        .enabled = true,
        .hour = 7,
        .minute = 30,
        .label = "WAKE",
    };
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_set_alarm(&alarm));

    char out[24] = {0};
    TEST_ASSERT_FALSE(yby_offline_eval_alarm(7, 29, out, sizeof(out)));
    TEST_ASSERT_TRUE(yby_offline_eval_alarm(7, 30, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("WAKE", out);
    /* Must not re-fire in the same minute */
    TEST_ASSERT_FALSE(yby_offline_eval_alarm(7, 30, out, sizeof(out)));
}

TEST_CASE("yby_offline queue tracks explicit drops and recovers via sync drain", "[yby_offline][recovery]")
{
    yby_offline_config_t cfg = {
        .partition_name = "offline",
        .namespace_name = "yby_qt",
        .max_events = 3,
        .drop_policy = YBY_OFFLINE_DROP_OLDEST,
    };
    esp_err_t err = yby_offline_init(&cfg);
    TEST_ASSERT_EQUAL(ESP_OK, err);

    /* Drain any leftover events first */
    size_t sent = 0;
    uint32_t ok_cnt = 0;
    yby_offline_sync_drain(mock_tx_ok, &ok_cnt, &sent);

    yby_offline_stats_t before = {0};
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_get_stats(&before));

    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_enqueue(YBY_OFFLINE_EVT_SYSTEM, "e1"));
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_enqueue(YBY_OFFLINE_EVT_SYSTEM, "e2"));
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_enqueue(YBY_OFFLINE_EVT_SYSTEM, "e3"));
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_enqueue(YBY_OFFLINE_EVT_SYSTEM, "e4"));

    yby_offline_stats_t after_full = {0};
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_get_stats(&after_full));
    TEST_ASSERT_EQUAL_UINT16(3, after_full.count);
    TEST_ASSERT_GREATER_THAN_UINT32(before.dropped_count, after_full.dropped_count);

    /* Failed TX must keep queued events intact (no silent loss) */
    sent = 0;
    yby_offline_sync_drain(mock_tx_fail, NULL, &sent);
    TEST_ASSERT_EQUAL_UINT32(0, sent);

    /* Partial TX commits popped item once and preserves remaining events */
    ok_cnt = 0;
    sent = 0;
    TEST_ASSERT_EQUAL(ESP_FAIL, yby_offline_sync_drain(mock_tx_fail_after_one, &ok_cnt, &sent));
    TEST_ASSERT_EQUAL_UINT32(1, sent);
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_get_stats(&after_full));
    TEST_ASSERT_EQUAL_UINT16(2, after_full.count);

    /* Successful TX drains remaining events cleanly and flush is safe no-op */
    ok_cnt = 0;
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_sync_drain(mock_tx_ok, &ok_cnt, &sent));
    TEST_ASSERT_EQUAL_UINT32(2, sent);
    TEST_ASSERT_EQUAL_UINT32(2, ok_cnt);
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_flush_nvs());
}
