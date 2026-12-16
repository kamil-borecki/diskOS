/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Applies an Engine playlist plan on the UI thread (playlist writes are UI-thread only, musicdb.c).
 * Thread model: g_mu guards the waiting-plan slot and the busy flag, nothing else, and is never held while
 * calling out. Everything else (g_a, the timer) belongs to the UI thread. Busy is set by a successful offer
 * and cleared on the UI thread when the apply ends, so the worker never plans during an apply. */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "lvgl/lvgl.h"
#include "eplapply.h"
#include "musicdb.h"
#include "playback.h"
#include "ratings.h"
#include "remote_backend.h"
#include "scanner.h"
#include "sdio.h"
#include "screens.h"
#include "i18n.h"
#include "ui_wake.h"

#define EPL_RETRY_STOPS 3   /* passes requested after consecutive failed stops */
#define EPL_TRIES 5   /* attempts per unit: song.db's UI connection has busy_timeout 0, so a passing lock fails one */

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static epl_plan g_wait;      /* the waiting plan (g_mu) */
static int g_has_wait;       /* g_wait holds a plan (g_mu) */
static int g_busy;           /* offered and not yet finished (g_mu) */

typedef enum { PH_START, PH_FILL, PH_FINISH } phase_t;

static struct {               /* UI thread only */
    epl_plan plan;
    size_t op;                /* index of the current op */
    phase_t phase;
    size_t off;               /* paths already added for the current op */
    long pid;                 /* pid of the current op's playlist; 0 until a CREATE has run */
    int tries;                /* failed attempts of the current unit */
    int waited;               /* the current op's wait for a closed view is logged */
    int complete;             /* no op skipped so far */
    int changed;              /* some unit succeeded */
} g_a;
static lv_timer_t *g_timer;
static int g_failed_stops;    /* consecutive applies that stopped on a failed unit; UI thread only */

int epl_ui_busy(void){
    pthread_mutex_lock(&g_mu);
    int b = g_busy;
    pthread_mutex_unlock(&g_mu);
    return b;
}

int epl_ui_offer(epl_plan *plan){
    pthread_mutex_lock(&g_mu);
    if(g_busy){ pthread_mutex_unlock(&g_mu); return 0; }
    g_wait = *plan;
    memset(plan, 0, sizeof *plan);
    g_has_wait = 1;
    g_busy = 1;
    pthread_mutex_unlock(&g_mu);
    return 1;
}

static const char *kind_name(epl_kind k){
    switch(k){ case EPL_CREATE: return "create"; case EPL_REPLACE: return "replace";
               case EPL_RENAME: return "rename"; case EPL_DELETE: return "delete"; }
    return "?";
}

static void next_op(void){
    g_a.op++; g_a.phase = PH_START; g_a.off = 0; g_a.pid = 0; g_a.tries = 0; g_a.waited = 0;
}

/* Every exit: free the plan, delete the timer, clear busy. */
static void apply_end(void){
    epl_plan_free(&g_a.plan);
    if(g_timer){ lv_timer_delete(g_timer); g_timer = NULL; }
    if(g_a.changed && screen_current() == SCR_LIBRARY) library_refresh();
    pthread_mutex_lock(&g_mu);
    g_busy = 0;
    pthread_mutex_unlock(&g_mu);
    /* The global Engine sync indicator also covers this staged UI-thread apply. */
    ui_notify(UI_WAKE_RATINGS);
}

static void abandon(const char *why){
    fprintf(stderr, "engineplaylists: apply stopped: %s\n", why);
    apply_end();
}

/* One unit of work for the current op. Returns 1 when it succeeded. */
static int do_unit(const epl_op *op){
    switch(op->kind){
    case EPL_CREATE:
        if(g_a.phase == PH_START){
            long pid = mdb_engine_playlist_create(op->uuid, op->list_id, op->name);
            if(!pid) return 0;
            g_a.pid = pid; g_a.phase = op->npaths ? PH_FILL : PH_FINISH;
            return 1;
        }
        break;
    case EPL_REPLACE:
        if(g_a.phase == PH_START){
            if(!mdb_engine_playlist_clear(op->pid, op->name)) return 0;
            g_a.pid = op->pid; g_a.phase = op->npaths ? PH_FILL : PH_FINISH;
            return 1;
        }
        break;
    case EPL_RENAME:
        if(!mdb_engine_playlist_rename(op->pid, op->name, op->hash)) return 0;
        next_op();
        return 1;
    case EPL_DELETE:
        if(!mdb_engine_playlist_delete(op->uuid, op->list_id, op->pid)) return 0;
        next_op();
        return 1;
    }
    if(g_a.phase == PH_FILL){
        size_t k = op->npaths - g_a.off;
        if(k > EPL_SLICE) k = EPL_SLICE;
        if(mdb_engine_playlist_add_paths(g_a.pid, (const char *const *)op->paths + g_a.off, (int)k) < 0) return 0;
        g_a.off += k;
        if(g_a.off >= op->npaths) g_a.phase = PH_FINISH;
        return 1;
    }
    /* PH_FINISH */
    if(!mdb_engine_playlist_finish(g_a.pid, op->name, op->hash)) return 0;
    next_op();
    return 1;
}

static void tick(lv_timer_t *t){
    (void)t;
    if(g_a.op >= g_a.plan.nops){
        if(g_a.complete && !mdb_engine_playlists_stamp_set(g_a.plan.stamp))
            fprintf(stderr, "engineplaylists: stamp not stored\n");
        if(g_a.changed) ui_toast(tr("Engine playlists updated"));
        g_failed_stops = 0;
        apply_end();
        return;
    }
    const epl_op *op = &g_a.plan.ops[g_a.op];
    long gate_pid = op->kind == EPL_CREATE ? g_a.pid : op->pid;
    epl_gate g = epl_apply_gate(playback_source() == PB_SRC_LOCAL, scanner_active(), sd_io_media_generation(),
                                g_a.plan.media_gen, plview_current_pid(), gate_pid);
    if(g == EPL_ABANDON){
        const char *why = playback_source() != PB_SRC_LOCAL ? "playback not local"
                        : scanner_active() ? "scan running" : "card changed";
        abandon(why);
        return;
    }
    if(g == EPL_SKIP_OP){
        /* An op that has already created or cleared its playlist waits for the view to close, so the list is not left
         * partly filled; one that has not started is skipped (the next plan retries it). */
        if(g_a.phase != PH_START){
            if(!g_a.waited){
                g_a.waited = 1;
                fprintf(stderr, "engineplaylists: %s pid %ld waits: its playlist view is open\n", kind_name(op->kind), gate_pid);
            }
            return;
        }
        fprintf(stderr, "engineplaylists: %s pid %ld skipped: its playlist view is open\n", kind_name(op->kind), gate_pid);
        g_a.complete = 0;
        next_op();
        return;
    }
    g_a.waited = 0;
    if(do_unit(op)){ g_a.changed = 1; g_a.tries = 0; return; }
    if(++g_a.tries >= EPL_TRIES){
        char why[96];
        snprintf(why, sizeof why, "%s pid %ld failed after %d attempts", kind_name(op->kind), gate_pid, g_a.tries);
        abandon(why);
        /* A lock collision should not stall the import until the next wake: ask for another pass. Only for this stop
         * (beaming, a scan or a media change end it elsewhere, and a new request there would loop), and at most 3 times
         * in a row so a failure that repeats cannot loop forever. */
        if(++g_failed_stops <= EPL_RETRY_STOPS) ratings_request_sync();
        else fprintf(stderr, "engineplaylists: not retrying again until an apply completes\n");
    }
}

void epl_ui_poll(void){
    if(g_timer) return;
    pthread_mutex_lock(&g_mu);
    int have = g_has_wait;
    if(have){ g_a.plan = g_wait; memset(&g_wait, 0, sizeof g_wait); g_has_wait = 0; }
    pthread_mutex_unlock(&g_mu);
    if(!have) return;
    g_a.op = 0; g_a.phase = PH_START; g_a.off = 0; g_a.pid = 0; g_a.tries = 0; g_a.waited = 0; g_a.complete = 1; g_a.changed = 0;
    g_timer = lv_timer_create(tick, EPL_TICK_MS, NULL);
    if(!g_timer) abandon("no timer");
}
