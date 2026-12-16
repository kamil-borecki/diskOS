/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* toast.c - transient feedback and the persistent Engine sync activity pill.
 * ui_toast("Imported 3 playlists") shows a pill on lv_layer_top that auto-dismisses.
 * Non-blocking, non-clickable (doesn't eat touches). Replaces any prior toast. */
#include "i18n.h"
#include "screens.h"
#include "theme.h"

static lv_obj_t   *g_toast;
static lv_timer_t *g_toast_timer;
static lv_obj_t   *g_sync;
static lv_timer_t *g_sync_delay;
static int         g_sync_wanted;

#define SYNC_DELAY_MS 300

static void sync_show(void)
{
    if(!g_sync_wanted || g_sync) return;
    g_sync = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(g_sync);
    lv_obj_set_style_bg_color(g_sync, TC(SURFACE_RAISED), 0);
    lv_obj_set_style_bg_opa(g_sync, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_sync, 14, 0);
    lv_obj_set_style_pad_hor(g_sync, 10, 0);
    lv_obj_set_style_pad_ver(g_sync, 7, 0);
    lv_obj_set_style_pad_column(g_sync, 7, 0);
    lv_obj_set_size(g_sync, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(g_sync, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_sync, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(g_sync, LV_ALIGN_BOTTOM_MID, 0, -18);
    lv_obj_clear_flag(g_sync, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_sync, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *spin = lv_spinner_create(g_sync);
    lv_obj_set_size(spin, 16, 16);
    lv_spinner_set_anim_params(spin, 800, 95);
    lv_obj_set_style_arc_width(spin, 2, LV_PART_MAIN);
    lv_obj_set_style_arc_width(spin, 2, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(spin, TC(BORDER), LV_PART_MAIN);
    lv_obj_set_style_arc_color(spin, TC(ACCENT_PRIMARY), LV_PART_INDICATOR);

    lv_obj_t *label = lv_label_create(g_sync);
    lv_label_set_text(label, tr("Syncing Engine..."));
    lv_obj_set_style_text_font(label, TF(UI_14), 0);
    lv_obj_set_style_text_color(label, TC(TEXT_PRIMARY), 0);
}

static void sync_delay_cb(lv_timer_t *timer)
{
    if(g_sync_delay == timer) g_sync_delay = NULL;
    lv_timer_delete(timer);
    sync_show();
}

void ui_sync_indicator(int visible)
{
    visible = !!visible;
    if(visible == g_sync_wanted) return;
    g_sync_wanted = visible;
    if(visible){
        g_sync_delay = lv_timer_create(sync_delay_cb, SYNC_DELAY_MS, NULL);
        if(!g_sync_delay) sync_show();
        else lv_timer_set_repeat_count(g_sync_delay, 1);
        return;
    }
    if(g_sync_delay){ lv_timer_delete(g_sync_delay); g_sync_delay = NULL; }
    if(g_sync){ lv_obj_delete_async(g_sync); g_sync = NULL; }
}

static void toast_hide_cb(lv_timer_t *t)
{
    if(g_toast){ lv_obj_delete_async(g_toast); g_toast = NULL; }
    if(g_toast_timer){ lv_timer_delete(g_toast_timer); g_toast_timer = NULL; }
}

void ui_toast_dismiss(void)
{
    toast_hide_cb(NULL);
}

int ui_toast_hint(const char *msg)
{
    if(g_toast || !msg) return 0;
    ui_toast(msg);
    return 1;
}

void ui_toast(const char *msg)
{
    if(!msg) return;
    msg = tr(msg);   /* the interface language; text with no entry (a name, a count) shows as given */
    if(g_toast){ lv_obj_delete_async(g_toast); g_toast = NULL; }
    if(g_toast_timer){ lv_timer_delete(g_toast_timer); g_toast_timer = NULL; }

    g_toast = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(g_toast);
    lv_obj_set_style_bg_color(g_toast, TC(SURFACE_RAISED), 0);
    lv_obj_set_style_bg_opa(g_toast, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_toast, 16, 0);
    lv_obj_set_style_pad_all(g_toast, 12, 0);
    lv_obj_set_size(g_toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(g_toast, 230, 0);   /* round-screen: bottom chord is narrow, keep the pill inside it */
    lv_obj_align(g_toast, LV_ALIGN_BOTTOM_MID, 0, -64);  /* raised off the clipped bottom edge into the wider chord */
    lv_obj_clear_flag(g_toast, LV_OBJ_FLAG_CLICKABLE);   /* let touches pass through */
    lv_obj_clear_flag(g_toast, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *l = lv_label_create(g_toast);
    lv_label_set_text(l, msg);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, 204);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(l, TF(USER_16), 0);   /* some toasts embed a filename/name: chain (issue #3) */
    lv_obj_set_style_text_color(l, TC(TEXT_PRIMARY), 0);

    g_toast_timer = lv_timer_create(toast_hide_cb, 2200, NULL);
}
