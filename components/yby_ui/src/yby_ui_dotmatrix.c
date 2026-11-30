#include "yby_ui_dotmatrix.h"
#include "yby_ui_theme.h"

#include <string.h>

/*
 * Lightweight 5x7 dot-matrix renderer using LVGL 9 LV_EVENT_DRAW_MAIN.
 * Zero extra framebuffer/canvas RAM; glyphs live strictly in flash (.rodata).
 * Each glyph is 7 rows; bits 4..0 represent columns left-to-right.
 */

typedef struct {
    char ch;
    uint8_t rows[7];
} dot_glyph_t;

static const dot_glyph_t s_glyphs[] = {
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}},
    {'3', {0x1F, 0x02, 0x04, 0x06, 0x01, 0x11, 0x0E}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
    {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
    {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
    {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
    {':', {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00}},
    {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
    {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
    {'%', {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}},
    {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
    {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
    {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
    {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
    {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
    {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
    {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
    {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
    {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
    {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
    {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}},
    {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
    {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
    {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
};

static const uint8_t *lookup_glyph(char ch)
{
    if (ch >= 'a' && ch <= 'z') {
        ch = (char)(ch - ('a' - 'A'));
    }
    for (size_t i = 0; i < sizeof(s_glyphs) / sizeof(s_glyphs[0]); ++i) {
        if (s_glyphs[i].ch == ch) {
            return s_glyphs[i].rows;
        }
    }
    return s_glyphs[(sizeof(s_glyphs) / sizeof(s_glyphs[0])) - 1U].rows;
}

static uint8_t glyph_cols(char ch)
{
    return (ch == ':') ? 3U : 5U;
}

static void dotmatrix_draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    const yby_dotmatrix_state_t *st = (const yby_dotmatrix_state_t *)lv_event_get_user_data(e);
    if (obj == NULL || st == NULL || st->text[0] == '\0') {
        return;
    }

    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t obj_coords;
    lv_obj_get_coords(obj, &obj_coords);

    const int32_t pitch = (int32_t)st->dot_size + (int32_t)st->dot_gap;
    const size_t len = strlen(st->text);

    int32_t total_w = 0;
    for (size_t i = 0; i < len; ++i) {
        int32_t cols = (int32_t)glyph_cols(st->text[i]);
        total_w += (cols * pitch) - (int32_t)st->dot_gap;
        if (i + 1U < len) {
            total_w += (int32_t)st->char_gap;
        }
    }
    const int32_t total_h = (7 * pitch) - (int32_t)st->dot_gap;

    int32_t box_w = obj_coords.x2 - obj_coords.x1 + 1;
    int32_t box_h = obj_coords.y2 - obj_coords.y1 + 1;
    int32_t cursor_x = obj_coords.x1 + (box_w - total_w) / 2;
    int32_t origin_y = obj_coords.y1 + (box_h - total_h) / 2;

    lv_draw_rect_dsc_t dsc_on;
    lv_draw_rect_dsc_init(&dsc_on);
    dsc_on.bg_color = lv_color_hex(st->color_on);
    dsc_on.bg_opa = LV_OPA_COVER;
    dsc_on.radius = (st->dot_size >= 4U) ? (int32_t)(st->dot_size / 2U) : 0;
    dsc_on.border_width = 0;

    lv_draw_rect_dsc_t dsc_off;
    lv_draw_rect_dsc_init(&dsc_off);
    dsc_off.bg_color = lv_color_hex(st->color_off);
    dsc_off.bg_opa = LV_OPA_COVER;
    dsc_off.radius = dsc_on.radius;
    dsc_off.border_width = 0;

    for (size_t i = 0; i < len; ++i) {
        char c = st->text[i];
        const uint8_t *rows = lookup_glyph(c);
        uint8_t cols = glyph_cols(c);
        uint8_t col_offset = (cols == 3U) ? 1U : 0U;

        for (uint8_t r = 0; r < 7U; ++r) {
            uint8_t bits = rows[r];
            for (uint8_t col = 0; col < cols; ++col) {
                uint8_t bit_idx = (uint8_t)(4U - (col + col_offset));
                bool active = ((bits >> bit_idx) & 0x01U) != 0U;
                if (!active && !st->draw_inactive_dots) {
                    continue;
                }

                lv_area_t dot;
                dot.x1 = cursor_x + ((int32_t)col * pitch);
                dot.y1 = origin_y + ((int32_t)r * pitch);
                dot.x2 = dot.x1 + (int32_t)st->dot_size - 1;
                dot.y2 = dot.y1 + (int32_t)st->dot_size - 1;
                lv_draw_rect(layer, active ? &dsc_on : &dsc_off, &dot);
            }
        }
        cursor_x += ((int32_t)cols * pitch) - (int32_t)st->dot_gap + (int32_t)st->char_gap;
    }
}

lv_obj_t *yby_ui_dotmatrix_create(lv_obj_t *parent,
                                  yby_dotmatrix_state_t *state,
                                  const char *initial_text,
                                  uint8_t dot_size,
                                  uint8_t dot_gap,
                                  uint8_t char_gap,
                                  uint32_t color_on,
                                  bool draw_inactive_dots)
{
    memset(state, 0, sizeof(*state));
    state->dot_size = (dot_size == 0U) ? 5U : dot_size;
    state->dot_gap = dot_gap;
    state->char_gap = char_gap;
    state->color_on = color_on;
    state->color_off = YBY_HEX_LINE;
    state->draw_inactive_dots = draw_inactive_dots;

    if (initial_text != NULL) {
        strncpy(state->text, initial_text, sizeof(state->text) - 1U);
    }

    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    lv_obj_add_event_cb(obj, dotmatrix_draw_cb, LV_EVENT_DRAW_MAIN, state);
    return obj;
}

void yby_ui_dotmatrix_set_text(lv_obj_t *obj, yby_dotmatrix_state_t *state, const char *text)
{
    if (obj == NULL || state == NULL) {
        return;
    }
    char next[YBY_DOTMATRIX_MAX_CHARS] = {0};
    if (text != NULL) {
        strncpy(next, text, sizeof(next) - 1U);
    }
    if (strcmp(state->text, next) != 0) {
        memcpy(state->text, next, sizeof(state->text));
        lv_obj_invalidate(obj);
    }
}

void yby_ui_dotmatrix_set_color(lv_obj_t *obj, yby_dotmatrix_state_t *state, uint32_t color_on)
{
    if (obj == NULL || state == NULL) {
        return;
    }
    if (state->color_on != color_on) {
        state->color_on = color_on;
        lv_obj_invalidate(obj);
    }
}
