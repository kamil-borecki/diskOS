/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Star ratings glue: a background worker that syncs the Disc's ratings with the Engine DJ library
 * on the SD card, and the UI-thread calls to read and set a rating. */
#ifndef RATINGS_H
#define RATINGS_H

void ratings_init(void);                          /* start the detached worker once (main thread) */
void ratings_request_sync(void);                  /* any thread; coalesces; the pass runs 2 s after the last request */
void ratings_poll_ui(void);                       /* UI thread only: shows a toast the worker queued */
int  ratings_get(const char *path);               /* stars 0..5 (0 = unrated), -1 = error */
int  ratings_set(const char *path, int stars);    /* 1 = stored and a sync requested, 0 = failed */

#endif
