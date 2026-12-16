/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Star ratings glue: one detached worker thread runs enginedb's sync pass under the SD leases.
 * Thread model: the worker owns every card and song.db access of a pass; the UI thread only sets the
 * request flag (g_mu) and, in ratings_poll_ui(), takes the queued toast (g_mu) and calls ui_toast. */
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>
#include "ratings.h"
#include "enginedb.h"
#include "musicdb.h"
#include "sdio.h"
#include "artcache.h"   /* sd_write_begin / sd_write_end */
#include "scanner.h"
#include "screens.h"    /* ui_toast */
#include "i18n.h"
#include "ui_wake.h"
#include "engineplaylists.h"
#include "eplapply.h"

#define RATINGS_DISC_DB   "/usr/data/fiio/db/song.db"
#define RATINGS_DEBOUNCE_MS 2000
#define RATINGS_SET_TRIES 3
#define RATINGS_SET_GAP_MS 30

static const char MSG_UNSUPPORTED[] = "Engine library not supported - ratings kept on the Disc";
static const char MSG_NO_SPACE[]    = "No space for the Engine backup - ratings kept on the Disc";
static const char MSG_SYNC_FAILED[] = "Couldn't sync ratings with Engine - ratings kept on the Disc";

enum { TOAST_NONE = -1, TOAST_UNSUPPORTED = 0, TOAST_NO_SPACE = 1, TOAST_SYNC_FAILED = 2, TOAST_KINDS = 3 };

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv;                 /* CLOCK_MONOTONIC, set up in ratings_init */
static int g_started;                       /* worker running (g_mu) */
static int g_requested;                     /* a pass is wanted (g_mu) */
static int g_syncing;                       /* worker is inside a pass (g_mu) */
static struct timespec g_last_req;          /* monotonic time of the latest request (g_mu) */
static int g_rating_changed;                /* a pass changed Disc ratings; UI must refresh (g_mu) */
static int g_toast_pending = TOAST_NONE;    /* message waiting for the UI thread (g_mu) */
static int g_toast_gen_valid[TOAST_KINDS];  /* a toast of this kind was queued for g_toast_gen[] (g_mu) */
static uint64_t g_toast_gen[TOAST_KINDS];   /* sd_io_media_generation() it was queued for (g_mu) */

static int ratings_abort(void *ctx){ (void)ctx; return !sd_io_allowed(); }

static const char *result_name(ed_result r){
    switch(r){
    case ED_OK: return "ok"; case ED_NO_LIBRARY: return "no library"; case ED_UNCHANGED: return "unchanged";
    case ED_UNSUPPORTED: return "unsupported"; case ED_NO_SPACE: return "no space";
    case ED_BACKUP_FAILED: return "backup failed"; case ED_BUSY: return "busy";
    case ED_ABORTED: return "aborted"; case ED_ERROR: return "error";
    }
    return "unknown";
}

/* Queue a toast at most once per card session (media generation). Worker thread. */
static void toast_post(int kind){
    uint64_t gen = sd_io_media_generation();
    int queued = 0;
    pthread_mutex_lock(&g_mu);
    if(!(g_toast_gen_valid[kind] && g_toast_gen[kind] == gen)){
        g_toast_gen_valid[kind] = 1; g_toast_gen[kind] = gen;
        g_toast_pending = kind;
        queued = 1;
    }
    pthread_mutex_unlock(&g_mu);
    if(queued) ui_notify(UI_WAKE_RATINGS);   /* outside g_mu; the main loop calls ratings_poll_ui() */
}

/* Publish worker activity without ever touching LVGL off the UI thread. */
static void syncing_set(int on){
    int changed;
    pthread_mutex_lock(&g_mu);
    changed = g_syncing != on;
    g_syncing = on;
    pthread_mutex_unlock(&g_mu);
    if(changed) ui_notify(UI_WAKE_RATINGS);
}

/* One pass. Returns without touching g_mu. Worker thread only. */
static void run_pass(void){
    if(scanner_active()){
        /* scanner_poll() in main.c requests a new sync once the scan finishes, whatever its outcome. */
        fprintf(stderr, "ratings: pass deferred, scan running\n");
        return;
    }
    if(!sd_io_begin()){
        fprintf(stderr, "ratings: pass skipped, SD access refused\n");
        return;
    }
    /* The card generation the plan is made under: read while the lease is held and before anything is planned, so a card
     * change during planning makes the apply's gate see a different generation. */
    uint64_t media_gen = sd_io_media_generation();
    if(!sd_write_begin()){
        sd_io_end();
        fprintf(stderr, "ratings: pass skipped, SD writes refused\n");
        return;
    }
    ed_config cfg = {
        .card_root = ED_CARD_ROOT, .disc_db = RATINGS_DISC_DB,
        .abort_fn = ratings_abort, .abort_ctx = NULL, .now = (int64_t)time(NULL),
    };
    ed_stats st = {0};
    ed_result r = ed_sync(&cfg, &st);
    /* Playlists share the pass's leases. First flush diskOS-owned playlists to Engine; then plan the
     * read-only Engine imports. Owned identities are excluded from that incoming plan. */
    int can_plan_incoming = r != ED_NO_LIBRARY && r != ED_UNSUPPORTED && r != ED_BUSY && r != ED_ABORTED;
    ed_result ow = ED_UNCHANGED;
    if(r == ED_OK || r == ED_UNCHANGED){
        ow = epl_owned_sync(&cfg);
        fprintf(stderr, "ratings: owned playlists %s\n", result_name(ow));
        if(ow == ED_UNSUPPORTED || ow == ED_NO_SPACE || ow == ED_BACKUP_FAILED || ow == ED_ERROR){
            if(ow == ED_UNSUPPORTED) toast_post(TOAST_UNSUPPORTED);
            else if(ow == ED_NO_SPACE) toast_post(TOAST_NO_SPACE);
            else toast_post(TOAST_SYNC_FAILED);
        }
        if(ow == ED_BUSY || ow == ED_ABORTED) can_plan_incoming = 0;
    } else fprintf(stderr, "engineplaylists: outbound skipped after ratings %s\n", result_name(r));
    /* Preserve read-only Engine imports even when a ratings/outgoing backup cannot be made. */
    if(can_plan_incoming){
        if(epl_ui_busy()){
            fprintf(stderr, "engineplaylists: planning skipped, an apply is still running\n");
        } else {
            epl_plan plan;
            ed_result pr = epl_prepare(&cfg, &plan);
            if(pr == ED_OK && plan.nops > 0){
                plan.media_gen = media_gen;
                if(epl_ui_offer(&plan)) ui_notify(UI_WAKE_RATINGS);   /* outside any lock */
            }
            epl_plan_free(&plan);
            fprintf(stderr, "ratings: playlists %s\n", result_name(pr));
        }
    }
    sd_write_end();
    sd_io_end();
    fprintf(stderr, "ratings: pass %s (pulled %d, written %d, engine won %d, unmatched %d)\n",
            result_name(r), st.pulled, st.written, st.engine_won, st.unmatched);
    if(st.pulled > 0 || st.engine_won > 0 || st.metadata_changed){
        pthread_mutex_lock(&g_mu);
        g_rating_changed = 1;
        pthread_mutex_unlock(&g_mu);
        ui_notify(UI_WAKE_RATINGS);   /* outside g_mu */
    }
    /* ED_BUSY and ED_ERROR follow an Engine commit only when song.db's commit then failed (enginedb.h): nothing
     * to undo, the next request retries. BUSY and ABORTED are passing states and get no toast; an error or a
     * failed backup will likely repeat, so it is shown once per card session. */
    if(r == ED_UNSUPPORTED) toast_post(TOAST_UNSUPPORTED);
    else if(r == ED_NO_SPACE) toast_post(TOAST_NO_SPACE);
    else if(r == ED_ERROR || r == ED_BACKUP_FAILED) toast_post(TOAST_SYNC_FAILED);
}

static void *worker(void *arg){
    (void)arg;
    pthread_mutex_lock(&g_mu);
    for(;;){
        while(!g_requested) pthread_cond_wait(&g_cv, &g_mu);
        /* Debounce: wait until 2 s have passed since the latest request. */
        for(;;){
            struct timespec dl = g_last_req;
            dl.tv_sec += RATINGS_DEBOUNCE_MS / 1000;
            dl.tv_nsec += (RATINGS_DEBOUNCE_MS % 1000) * 1000000L;
            if(dl.tv_nsec >= 1000000000L){ dl.tv_sec++; dl.tv_nsec -= 1000000000L; }
            struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
            if(now.tv_sec > dl.tv_sec || (now.tv_sec == dl.tv_sec && now.tv_nsec >= dl.tv_nsec)) break;
            pthread_cond_timedwait(&g_cv, &g_mu, &dl);
        }
        g_requested = 0;    /* a request that arrives during the pass sets it again */
        pthread_mutex_unlock(&g_mu);
        syncing_set(1);
        run_pass();
        syncing_set(0);
        pthread_mutex_lock(&g_mu);
    }
    return NULL;
}

void ratings_init(void){
    pthread_mutex_lock(&g_mu);
    if(g_started){ pthread_mutex_unlock(&g_mu); return; }
    pthread_condattr_t ca;
    pthread_condattr_init(&ca);
    pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
    int ok = pthread_cond_init(&g_cv, &ca) == 0;
    pthread_condattr_destroy(&ca);
    pthread_t th;
    if(ok && pthread_create(&th, NULL, worker, NULL) == 0){
        pthread_detach(th);
        g_started = 1;
    } else fprintf(stderr, "ratings: worker thread not started\n");
    pthread_mutex_unlock(&g_mu);
}

void ratings_request_sync(void){
    pthread_mutex_lock(&g_mu);
    g_requested = 1;
    clock_gettime(CLOCK_MONOTONIC, &g_last_req);
    if(g_started) pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mu);
}

void ratings_poll_ui(void){
    pthread_mutex_lock(&g_mu);
    int kind = g_toast_pending;
    g_toast_pending = TOAST_NONE;
    int changed = g_rating_changed;
    g_rating_changed = 0;
    int syncing = g_syncing;
    pthread_mutex_unlock(&g_mu);
    epl_ui_poll();
    ui_sync_indicator(syncing || epl_ui_busy());
    if(changed) npmenu_rating_changed();
    if(kind == TOAST_UNSUPPORTED) ui_toast(tr(MSG_UNSUPPORTED));
    else if(kind == TOAST_NO_SPACE) ui_toast(tr(MSG_NO_SPACE));
    else if(kind == TOAST_SYNC_FAILED) ui_toast(tr(MSG_SYNC_FAILED));
}

int ratings_get(const char *path){ return mdb_rating_get(path); }

int ratings_set(const char *path, int stars){
    /* song.db's UI connection has busy_timeout 0: a writer holding it makes one attempt fail. */
    for(int i = 0; i < RATINGS_SET_TRIES; i++){
        if(mdb_rating_set(path, stars)){
            ratings_request_sync();
            return 1;
        }
        if(i + 1 < RATINGS_SET_TRIES){
            struct timespec ts = { 0, RATINGS_SET_GAP_MS * 1000000L };
            nanosleep(&ts, NULL);
        }
    }
    return 0;
}
