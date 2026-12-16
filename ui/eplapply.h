/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Engine playlists: hand-off of a plan from the ratings worker to the UI thread, and the UI-thread apply
 * (an LVGL timer doing one bounded unit per tick). */
#ifndef EPLAPPLY_H
#define EPLAPPLY_H

#include "engineplaylists.h"

/* Paths added per tick. PROVISIONAL: 200 until Kamil's device measurement (plan Task 1) sets the real value. */
#define EPL_SLICE   200
#define EPL_TICK_MS 40

int  epl_ui_busy(void);                 /* any thread: a plan is waiting or being applied */
int  epl_ui_offer(epl_plan *plan);      /* worker: moves *plan in (zeroing it) and returns 1; 0 when busy, *plan untouched */
void epl_ui_poll(void);                 /* UI thread: starts the apply timer for a waiting plan */

#endif
