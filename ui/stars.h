/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* stars.h - a row of drawn five-point stars (the UI fonts have no star glyph). */
#ifndef STARS_H
#define STARS_H
#include "lvgl/lvgl.h"

/* `total` stars of `star_px` pixels in a row, none filled. Filled stars use the accent colour, empty ones a muted
 * outline. The object is not clickable; the caller makes its parent the touch target. */
lv_obj_t *stars_create(lv_obj_t *parent, int32_t star_px, int total);
/* the first `filled` stars (clamped to 0..total) are drawn filled */
void stars_set(lv_obj_t *stars, int filled);

#endif
