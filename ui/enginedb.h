/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Engine DJ library access for star ratings. This part is pure logic (no LVGL, no diskOS globals):
 * path folding and resolution, the schema gate and the merge rule. */
#ifndef ENGINEDB_H
#define ENGINEDB_H

#include <stddef.h>
#include <stdint.h>

#define ED_CARD_ROOT "/tmp/sdcard"
#define ED_PATH_MAX  1024

/* Compare two UTF-8 strings after simple case folding of U+0041-U+005A, U+00C0-U+00DE (not U+00D7)
 * and U+0100-U+017F (Unicode CaseFolding.txt simple mappings). Everything else, and invalid UTF-8,
 * compares byte for byte. Returns <0, 0, >0. */
int ed_fold_cmp(const char *a, const char *b);

/* Engine path "../X" -> card_root "/" X. 0 on success, -1 for NULL, empty, absolute, missing leading
 * "../", a second "../", any "/./", "/../" or "//", or when the result does not fit in cap. */
int ed_resolve_path(const char *engine_path, const char *card_root, char *out, size_t cap);

/* Engine schemaVersion gate: exactly 3.0.0 .. 3.0.3. */
int ed_schema_supported(int major, int minor, int patch);

/* Engine rating 0,20,..,100 <-> stars 0..5. Both clamp. */
int ed_stars_from_engine(int rating);
int ed_engine_from_stars(int stars);

typedef enum { ED_TAKE_ENGINE = 0, ED_WRITE_DISC = 1 } ed_decision;

/* Merge rule for one track. base == -1 means NULL (never synced). */
ed_decision ed_merge(int pending, int base, int disc_stars, int engine_stars);

#endif
