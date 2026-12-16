/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Engine DJ playlists on the Disc: pure planning helpers (chain order, names, member hash, plan decision,
 * apply gate) and the identity table / stamp SQL. */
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

/* ---- identity table (song.db) ---- */
extern const char EPL_DISC_DDL[];

typedef struct { char *uuid; int64_t list_id; long pid; char *name; char *hash; int owned; } epl_ident;

/* *out is malloc'd (NULL for an empty table); free with epl_idents_free. Returns 1 ok, 0 error. */
int epl_identity_load(sqlite3 *d, epl_ident **out, size_t *n);
void epl_idents_free(epl_ident *v, size_t n);
int epl_identity_put(sqlite3 *d, const char *uuid, int64_t list_id, long pid, const char *name, const char *hash);
/* 1 when exactly one row changed. */
int epl_identity_update(sqlite3 *d, long pid, const char *name, const char *hash);
/* 1 ok, also when no row matched. */
int epl_identity_drop(sqlite3 *d, const char *uuid, int64_t list_id);
int epl_identity_drop_pid(sqlite3 *d, long pid);
/* 1, 0, or -1 on error. */
int epl_is_engine(sqlite3 *d, long pid);
int epl_is_owned(sqlite3 *d, long pid);
int epl_is_readonly(sqlite3 *d, long pid);   /* imported Engine playlist, excluding diskOS-owned mirrors */
int epl_owned_mark(sqlite3 *d, long pid);
int epl_owned_tombstone(sqlite3 *d, long pid); /* retain mapping until Engine delete succeeds */
/* Highest identity PID (0 when none); *ok is 1 on success, 0 on error. */
long long epl_max_pid(sqlite3 *d, int *ok);

/* Stamp in DISKOS_ENGINE_META (needs ED_DISC_DDL). get: 1 found, 0 none, -1 error. */
int epl_stamp_get(sqlite3 *d, char *out, size_t cap);
int epl_stamp_set(sqlite3 *d, const char *stamp);

/* ---- plan decision ---- */
typedef struct { int64_t list_id; char *name; char **paths; size_t npaths; char hash[EPL_HASH_LEN + 1]; } epl_list;
typedef enum { EPL_CREATE, EPL_REPLACE, EPL_RENAME, EPL_DELETE } epl_kind;
typedef struct {
    epl_kind kind; char *uuid; int64_t list_id; long pid; char *name;
    char hash[EPL_HASH_LEN + 1]; char **paths; size_t npaths;
} epl_op;
typedef struct { epl_op *ops; size_t nops; char stamp[EPL_STAMP_MAX]; uint64_t media_gen; } epl_plan;

/* Frees everything and zeroes *p; safe on a zeroed plan. */
void epl_plan_free(epl_plan *p);

/* Compare Engine lists with the identity rows; pids are the Disc's existing playlist PIDs. DELETEs come
 * first, then the other ops in list order. The plan copies every string. 1 ok, 0 out of memory
 * (*out zeroed). */
int epl_decide(const char *uuid, const epl_list *lists, size_t nl, const epl_ident *idents, size_t ni,
               const long *pids, size_t np, epl_plan *out);

/* ---- worker side: Engine library into a plan ---- */
/* Plan the Engine playlists for the card in cfg. Opens song.db itself (with ED_DISC_DDL and EPL_DISC_DDL).
 * ED_UNCHANGED, without opening Engine, when ed_stamp_now equals the stored stamp. Otherwise reads Engine
 * through ed_lib_open (so its refusals and failures pass through: ED_NO_LIBRARY, ED_UNSUPPORTED, ED_BUSY,
 * ED_ERROR, with no plan and no playlist change) and compares the lists with the identity rows. With no
 * ops it stores the stamp itself and returns ED_OK with an empty plan; with ops it puts the stamp in
 * out->stamp for the apply to store. out is zeroed first; free it with epl_plan_free. Engine is only read. */
ed_result epl_prepare(const ed_config *cfg, epl_plan *out);
/* Push diskOS-owned playlist state to Engine. Imported Engine playlists remain read-only. */
ed_result epl_owned_sync(const ed_config *cfg);

/* ---- apply gate (pure) ---- */
typedef enum { EPL_GO, EPL_SKIP_OP, EPL_ABANDON } epl_gate;
epl_gate epl_apply_gate(int local, int scanning, uint64_t gen_now, uint64_t gen_plan, long open_pid, long op_pid);

#endif
