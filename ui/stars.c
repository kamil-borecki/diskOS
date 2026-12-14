/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* stars.c - drawn five-point stars. The ten vertices of a star (five outer points, five inner corners) are placed on
 * two circles around the star centre: outer radius R = star_px / 2, inner radius r = R * 0.382 (the regular pentagram
 * ratio), vertex k at angle -90 + 36 k degrees (outer for even k, inner for odd k), so one point faces straight up.
 * A filled star is a fan of ten triangles (centre, vertex k, vertex k + 1); an empty star is the ten edges as lines. */
#include "stars.h"
#include "theme.h"
#include <math.h>
#include <stdint.h>

#define STAR_GAP 4
#define STAR_INNER 0.382f

/* the object state packed into user_data: filled | total << 8 | star_px << 16 */
static inline uintptr_t pack(int filled, int total, int px){ return (uintptr_t)filled | ((uintptr_t)total << 8) | ((uintptr_t)px << 16); }

static void star_vertices(float cx, float cy, float outer, lv_point_precise_t v[10]){
    for(int k = 0; k < 10; k++){
        float a = (-90.0f + 36.0f * (float)k) * 3.14159265f / 180.0f, r = (k & 1) ? outer * STAR_INNER : outer;
        v[k].x = cx + r * cosf(a);
        v[k].y = cy + r * sinf(a);
    }
}

static void stars_draw_cb(lv_event_t *e){
    lv_obj_t *o = lv_event_get_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    uintptr_t u = (uintptr_t)lv_obj_get_user_data(o);
    int filled = (int)(u & 0xff), total = (int)((u >> 8) & 0xff), px = (int)((u >> 16) & 0xffff);
    lv_area_t a; lv_obj_get_coords(o, &a);

    lv_draw_triangle_dsc_t tri; lv_draw_triangle_dsc_init(&tri);
    tri.bg_color = TC(ACCENT_PRIMARY); tri.bg_opa = LV_OPA_COVER;
    lv_draw_line_dsc_t ln; lv_draw_line_dsc_init(&ln);
    ln.color = TC(TEXT_MUTED); ln.width = 2; ln.opa = LV_OPA_COVER; ln.round_start = ln.round_end = 1;

    for(int i = 0; i < total; i++){
        float cx = (float)a.x1 + (float)px / 2.0f + (float)(i * (px + STAR_GAP));
        float cy = (float)a.y1 + (float)px / 2.0f + 0.5f;   /* the star's visual centre sits slightly below the circle centre */
        lv_point_precise_t v[10];
        star_vertices(cx, cy, (float)px / 2.0f, v);
        if(i < filled){
            for(int k = 0; k < 10; k++){
                tri.p[0].x = cx; tri.p[0].y = cy;
                tri.p[1] = v[k]; tri.p[2] = v[(k + 1) % 10];
                lv_draw_triangle(layer, &tri);
            }
        } else {
            for(int k = 0; k < 10; k++){
                ln.p1 = v[k]; ln.p2 = v[(k + 1) % 10];
                lv_draw_line(layer, &ln);
            }
        }
    }
}

lv_obj_t *stars_create(lv_obj_t *parent, int32_t star_px, int total){
    if(total < 1) total = 1;
    if(total > 20) total = 20;
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(o, star_px * total + STAR_GAP * (total - 1), star_px + 1);
    lv_obj_set_user_data(o, (void *)pack(0, total, (int)star_px));
    lv_obj_add_event_cb(o, stars_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    return o;
}

void stars_set(lv_obj_t *o, int filled){
    if(!o) return;
    uintptr_t u = (uintptr_t)lv_obj_get_user_data(o);
    int total = (int)((u >> 8) & 0xff), px = (int)((u >> 16) & 0xffff);
    if(filled < 0) filled = 0;
    if(filled > total) filled = total;
    if((int)(u & 0xff) == filled) return;
    lv_obj_set_user_data(o, (void *)pack(filled, total, px));
    lv_obj_invalidate(o);
}
