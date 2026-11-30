#include "unity.h"
#include "yby_telemetry.h"

TEST_CASE("yby_telemetry safely ignores null or empty metric and event fields", "[yby_telemetry]")
{
    uint32_t before = yby_telemetry_get_total_errors();

    yby_telemetry_metric_int(NULL, 1, "%");
    yby_telemetry_metric_int("", 1, "%");
    yby_telemetry_metric_int("battery_pct", 75, "%");
    yby_telemetry_metric_int("session_time_ms", 1500, NULL);

    yby_telemetry_metric_uint(NULL, 10, NULL);
    yby_telemetry_metric_uint("offline_queue_count", 2, NULL);
    yby_telemetry_metric_uint("reset_count", 1, "");

    yby_telemetry_metric_str(NULL, "AWAKE");
    yby_telemetry_metric_str("state", NULL);
    yby_telemetry_metric_str("state", "AWAKE");

    yby_telemetry_event(NULL, "boot_complete", NULL);
    yby_telemetry_event("system", NULL, NULL);
    yby_telemetry_event("system", "boot_complete", "NORMAL");

    /* Metrics and events must never increment error counters */
    TEST_ASSERT_EQUAL_UINT32(before, yby_telemetry_get_total_errors());
}

TEST_CASE("yby_telemetry tracks known, unknown and null error buckets accurately", "[yby_telemetry][error]")
{
    uint32_t ble_before = yby_telemetry_get_error_count("ble");
    uint32_t pmu_before = yby_telemetry_get_error_count("pmu");
    uint32_t other_before = yby_telemetry_get_error_count("other");
    uint32_t total_before = yby_telemetry_get_total_errors();

    yby_telemetry_error("ble", "UNAUTH_TIMEOUT", "test");
    yby_telemetry_error("pmu", "READ_FAIL", NULL);
    yby_telemetry_error("custom_unknown", "E_CUSTOM", "fallback_other");
    yby_telemetry_error(NULL, NULL, NULL);

    TEST_ASSERT_EQUAL_UINT32(ble_before + 1U, yby_telemetry_get_error_count("ble"));
    TEST_ASSERT_EQUAL_UINT32(pmu_before + 1U, yby_telemetry_get_error_count("pmu"));
    TEST_ASSERT_EQUAL_UINT32(other_before + 2U, yby_telemetry_get_error_count("other"));
    TEST_ASSERT_EQUAL_UINT32(total_before + 4U, yby_telemetry_get_total_errors());

    /* Querying NULL or unknown bucket name returns 0 safely */
    TEST_ASSERT_EQUAL_UINT32(0U, yby_telemetry_get_error_count(NULL));
    TEST_ASSERT_EQUAL_UINT32(0U, yby_telemetry_get_error_count("nonexistent_bucket"));
}
