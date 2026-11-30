#include "yby_ble.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool is_leap_year(uint16_t y)
{
    return ((y % 4U == 0U) && (y % 100U != 0U)) || (y % 400U == 0U);
}

static uint8_t days_in_month(uint16_t y, uint8_t m)
{
    static const uint8_t k_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1U || m > 12U) {
        return 0U;
    }
    if (m == 2U && is_leap_year(y)) {
        return 29U;
    }
    return k_days[m - 1U];
}

static uint8_t compute_weekday(uint16_t y, uint8_t m, uint8_t d)
{
    /* Sakamoto algorithm: 0=Sunday .. 6=Saturday (matches PCF8563 weekday) */
    static const uint8_t t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3U) {
        y--;
    }
    return (uint8_t)((y + y / 4U - y / 100U + y / 400U + t[m - 1U] + d) % 7U);
}

size_t yby_ble_json_escape(const char *src, char *dst, size_t dst_len)
{
    if (dst == NULL || dst_len == 0U) {
        return 0U;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return 0U;
    }

    size_t w = 0;
    for (size_t i = 0; src[i] != '\0'; ++i) {
        unsigned char c = (unsigned char)src[i];
        const char *esc = NULL;
        if (c == '"') {
            esc = "\\\"";
        } else if (c == '\\') {
            esc = "\\\\";
        } else if (c == '\n') {
            esc = "\\n";
        } else if (c == '\r') {
            esc = "\\r";
        } else if (c == '\t') {
            esc = "\\t";
        } else if (c < 0x20U || c == 0x7FU) {
            /* Strip non-printable control characters */
            continue;
        }

        if (esc != NULL) {
            if (w + 2U >= dst_len) {
                break;
            }
            dst[w++] = esc[0];
            dst[w++] = esc[1];
        } else {
            if (w + 1U >= dst_len) {
                break;
            }
            dst[w++] = (char)c;
        }
    }
    dst[w] = '\0';
    return w;
}

bool yby_ble_parse_iso_datetime(const char *iso, yby_rtc_time_t *out_time)
{
    if (iso == NULL || out_time == NULL) {
        return false;
    }
    /* Strict format: "YYYY-MM-DD HH:MM:SS" (19 chars; optional trailing whitespace rejected) */
    if (strlen(iso) != 19U) {
        return false;
    }
    if (iso[4] != '-' || iso[7] != '-' || iso[10] != ' ' || iso[13] != ':' || iso[16] != ':') {
        return false;
    }
    static const uint8_t digit_pos[] = {0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 17, 18};
    for (size_t i = 0; i < sizeof(digit_pos); ++i) {
        if (!isdigit((unsigned char)iso[digit_pos[i]])) {
            return false;
        }
    }

    unsigned y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (sscanf(iso, "%4u-%2u-%2u %2u:%2u:%2u", &y, &mo, &d, &h, &mi, &s) != 6) {
        return false;
    }
    if (y < 2024U || y > 2099U) {
        return false;
    }
    if (mo < 1U || mo > 12U) {
        return false;
    }
    uint8_t max_d = days_in_month((uint16_t)y, (uint8_t)mo);
    if (d < 1U || d > max_d) {
        return false;
    }
    if (h > 23U || mi > 59U || s > 59U) {
        return false;
    }

    out_time->year = (uint16_t)y;
    out_time->month = (uint8_t)mo;
    out_time->day = (uint8_t)d;
    out_time->weekday = compute_weekday((uint16_t)y, (uint8_t)mo, (uint8_t)d);
    out_time->hour = (uint8_t)h;
    out_time->minute = (uint8_t)mi;
    out_time->second = (uint8_t)s;
    out_time->valid = true;
    return true;
}

bool yby_ble_parse_confirm_payload(const char *raw,
                                   uint32_t *out_req_id,
                                   char *out_action,
                                   size_t action_len,
                                   char *out_target,
                                   size_t target_len,
                                   char *out_params,
                                   size_t params_len)
{
    if (raw == NULL || out_req_id == NULL) {
        return false;
    }
    const char *colon = strchr(raw, ':');
    if (colon == NULL || colon == raw || colon[1] == '\0') {
        return false;
    }
    for (const char *p = raw; p < colon; ++p) {
        if (!isdigit((unsigned char)*p)) {
            return false;
        }
    }
    char *endptr = NULL;
    unsigned long id_val = strtoul(raw, &endptr, 10);
    if (endptr != colon || id_val == 0UL || id_val > 0xFFFFFFFFUL) {
        return false;
    }

    *out_req_id = (uint32_t)id_val;
    const char *body = colon + 1;

    /* Structured format: "<id>:<action>|<target>|<params>", or legacy "<id>:<question>" */
    const char *p1 = strchr(body, '|');
    if (p1 != NULL) {
        const char *p2 = strchr(p1 + 1, '|');
        size_t act_n = (size_t)(p1 - body);
        if (out_action != NULL && action_len > 0U) {
            snprintf(out_action, action_len, "%.*s", (int)act_n, body);
        }
        if (p2 != NULL) {
            size_t tgt_n = (size_t)(p2 - (p1 + 1));
            if (out_target != NULL && target_len > 0U) {
                snprintf(out_target, target_len, "%.*s", (int)tgt_n, p1 + 1);
            }
            if (out_params != NULL && params_len > 0U) {
                snprintf(out_params, params_len, "%s", p2 + 1);
            }
        } else {
            if (out_target != NULL && target_len > 0U) {
                snprintf(out_target, target_len, "YBY CORE");
            }
            if (out_params != NULL && params_len > 0U) {
                snprintf(out_params, params_len, "%s", p1 + 1);
            }
        }
    } else {
        if (out_action != NULL && action_len > 0U) {
            snprintf(out_action, action_len, "CONFIRMAR ACAO");
        }
        if (out_target != NULL && target_len > 0U) {
            snprintf(out_target, target_len, "YBY CORE");
        }
        if (out_params != NULL && params_len > 0U) {
            snprintf(out_params, params_len, "%s", body);
        }
    }
    return true;
}
