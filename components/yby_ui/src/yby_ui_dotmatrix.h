#ifndef YBY_UI_DOTMATRIX_H
#define YBY_UI_DOTMATRIX_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#define YBY_DOTMATRIX_MAX_CHARS 12

typedef struct {
    char text[YBY_DOTMATRIX_MAX_CHARS];
    uint8_t dot_size;
    uint8_t dot_gap;
    uint8_t char_gap;
    uint32_t color_on;
    uint32_t color_off;
    bool draw_inactive_dots;
} yby_dotmatrix_state_t;

lv_obj_t *yby_ui_dotmatrix_create(lv_obj_t *parent,
                                  yby_dotmatrix_state_t *state,
                                  const char *initial_text,
                                  uint8_t dot_size,
                                  uint8_t dot_gap,
                                  uint8_t char_gap,
                                  uint32_t color_on,
                                  bool draw_inactive_dots);

void yby_ui_dotmatrix_set_text(lv_obj_t *obj, yby_dotmatrix_state_t *state, const char *text);
void yby_ui_dotmatrix_set_color(lv_obj_t *obj, yby_dotmatrix_state_t *state, uint32_t color_on);

#endif /* YBY_UI_DOTMATRIX_H */
