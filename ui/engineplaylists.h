/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Engine DJ playlists on the Disc: pure planning helpers (chain order, names, member hash). */
#ifndef ENGINEPLAYLISTS_H
#define ENGINEPLAYLISTS_H

#include <stdint.h>
#include <stddef.h>
#include "enginedb.h"

#define EPL_NAME_MAX  159   /* MDB_STR 160 minus NUL */
#define EPL_HASH_LEN  16
#define EPL_STAMP_MAX 128

typedef struct { int64_t id, next; } epl_link;

/* Order items by their next-links (next 0 ends the chain). Returns 1 with out in chain order, or 0
 * with out in ascending id when the chain is broken (no tail, repeated next, cycle, item not reached,
 * dangling next). n == 0 returns 1. out must hold n entries. */
int epl_chain_order(const epl_link *items, size_t n, int64_t *out);

/* Cut s in place to at most max bytes, at a UTF-8 character boundary. */
void epl_utf8_cut(char *s, size_t max);

/* Join titles root first with " / ". Each title is trimmed of ASCII whitespace; NULL or empty becomes
 * "Untitled". Returns 1, or 0 (out set to "") when the result plus NUL does not fit cap. */
int epl_join_path(const char *const *titles, size_t n, char *out, size_t cap);

typedef struct { int64_t list_id; const char *base; char name[EPL_NAME_MAX + 1]; } epl_name_in;

/* Fill items[i].name: base cut to 159 bytes; duplicates (ed_fold_cmp, by ascending list_id) get " (k)"
 * from k = 2; a clash with any disc_names entry adds " (Engine)" before it. Total at most 159 bytes. */
void epl_make_names(epl_name_in *items, size_t n, const char *const *disc_names, size_t nd);

/* FNV-1a 64 over each path's bytes plus one '\n', as 16 lowercase hex digits. */
void epl_hash_paths(const char *const *paths, size_t n, char out[EPL_HASH_LEN + 1]);

#endif
