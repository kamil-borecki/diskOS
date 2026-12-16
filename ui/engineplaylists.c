/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Engine DJ playlists on the Disc: pure planning helpers (chain order, names, member hash). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engineplaylists.h"

static int cmp_i64(const void *a, const void *b){
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return x < y ? -1 : x > y;
}

static void ascending(const epl_link *items, size_t n, int64_t *out){
    for(size_t i = 0; i < n; i++) out[i] = items[i].id;
    qsort(out, n, sizeof *out, cmp_i64);
}

typedef struct { int64_t next; size_t idx; } by_next_t;
static int cmp_by_next(const void *a, const void *b){
    const by_next_t *x = a, *y = b;
    if(x->next != y->next) return x->next < y->next ? -1 : 1;
    return x->idx < y->idx ? -1 : x->idx > y->idx;
}

/* O(n log n): the predecessor of X is the item whose next == X, found by binary search in a copy sorted by next. */
int epl_chain_order(const epl_link *items, size_t n, int64_t *out){
    if(n == 0) return 1;
    size_t tail = n, tails = 0;
    for(size_t i = 0; i < n; i++) if(items[i].next == 0){ tail = i; tails++; }
    if(tails != 1) goto broken;
    by_next_t *bn = malloc(n * sizeof *bn);
    if(!bn) goto broken;
    for(size_t i = 0; i < n; i++){ bn[i].next = items[i].next; bn[i].idx = i; }
    qsort(bn, n, sizeof *bn, cmp_by_next);
    /* Walk back from the tail. A step that finds none or more than one predecessor, or runs past n steps,
     * means a broken chain. */
    size_t cur = tail;
    for(size_t k = n; k-- > 0;){
        out[k] = items[cur].id;
        if(k == 0) break;
        size_t lo = 0, hi = n;
        while(lo < hi){ size_t m = lo + (hi - lo) / 2; if(bn[m].next < items[cur].id) lo = m + 1; else hi = m; }
        if(lo >= n || bn[lo].next != items[cur].id || (lo + 1 < n && bn[lo + 1].next == items[cur].id)){ free(bn); goto broken; }
        cur = bn[lo].idx;
    }
    free(bn);
    /* All n slots were filled by n distinct predecessor steps only if ids are distinct; verify. */
    int64_t *chk = malloc(n * sizeof *chk), *asc = malloc(n * sizeof *asc);
    int ok = 0;
    if(chk && asc){
        memcpy(chk, out, n * sizeof *chk);
        qsort(chk, n, sizeof *chk, cmp_i64);
        ascending(items, n, asc);
        ok = memcmp(chk, asc, n * sizeof *chk) == 0;
        for(size_t i = 1; ok && i < n; i++) if(chk[i] == chk[i - 1]) ok = 0;
    }
    free(chk); free(asc);
    if(ok) return 1;
broken:
    ascending(items, n, out);
    return 0;
}

void epl_utf8_cut(char *s, size_t max){
    size_t len = strlen(s);
    if(len <= max) return;
    while(max > 0 && ((unsigned char)s[max] & 0xC0) == 0x80) max--;
    s[max] = 0;
}

int epl_join_path(const char *const *titles, size_t n, char *out, size_t cap){
    if(cap == 0) return 0;
    size_t len = 0;
    for(size_t i = 0; i < n; i++){
        const char *t = titles[i] ? titles[i] : "";
        size_t a = 0, b = strlen(t);
        while(a < b && (t[a] == ' ' || t[a] == '\t' || t[a] == '\n' || t[a] == '\r' || t[a] == '\v' || t[a] == '\f')) a++;
        while(b > a && (t[b-1] == ' ' || t[b-1] == '\t' || t[b-1] == '\n' || t[b-1] == '\r' || t[b-1] == '\v' || t[b-1] == '\f')) b--;
        const char *p = t + a; size_t pl = b - a;
        if(pl == 0){ p = "Untitled"; pl = 8; }
        size_t sep = i ? 3 : 0;
        if(len + sep + pl + 1 > cap){ out[0] = 0; return 0; }
        if(sep){ memcpy(out + len, " / ", 3); len += 3; }
        memcpy(out + len, p, pl); len += pl;
    }
    out[len] = 0;
    return 1;
}

/* Copy base cut to EPL_NAME_MAX bytes at a character boundary. The copy keeps a few bytes past the
 * limit so the cut sees whether the next byte continues a character. */
static void make_key(const char *base, char key[EPL_NAME_MAX + 5]){
    size_t l = strnlen(base, EPL_NAME_MAX + 4);
    memcpy(key, base, l);
    key[l] = 0;
    epl_utf8_cut(key, EPL_NAME_MAX);
}

void epl_make_names(epl_name_in *items, size_t n, const char *const *disc_names, size_t nd){
    for(size_t i = 0; i < n; i++){
        char key[EPL_NAME_MAX + 5], other[EPL_NAME_MAX + 5];
        make_key(items[i].base, key);
        size_t rank = 1;
        for(size_t j = 0; j < n; j++){
            if(j == i || items[j].list_id >= items[i].list_id) continue;
            make_key(items[j].base, other);
            if(ed_fold_cmp(key, other) == 0) rank++;
        }
        int clash = 0;
        for(size_t j = 0; j < nd && !clash; j++)
            if(disc_names[j] && ed_fold_cmp(key, disc_names[j]) == 0) clash = 1;
        char suffix[32] = "";
        size_t sl = 0;
        if(clash) sl += (size_t)snprintf(suffix + sl, sizeof suffix - sl, " (Engine)");
        if(rank >= 2) snprintf(suffix + sl, sizeof suffix - sl, " (%zu)", rank);
        sl = strlen(suffix);
        epl_utf8_cut(key, EPL_NAME_MAX - sl);
        memcpy(items[i].name, key, strlen(key));
        memcpy(items[i].name + strlen(key), suffix, sl + 1);
    }
}

void epl_hash_paths(const char *const *paths, size_t n, char out[EPL_HASH_LEN + 1]){
    uint64_t h = 0xcbf29ce484222325ULL;
    for(size_t i = 0; i < n; i++){
        for(const unsigned char *p = (const unsigned char *)paths[i]; *p; p++){ h ^= *p; h *= 0x100000001b3ULL; }
        h ^= 0x0A; h *= 0x100000001b3ULL;
    }
    snprintf(out, EPL_HASH_LEN + 1, "%016llx", (unsigned long long)h);
}

/* ---- identity table ---- */
const char EPL_DISC_DDL[] =
    "CREATE TABLE IF NOT EXISTS DISKOS_ENGINE_PLAYLISTS("
    "ENGINE_UUID TEXT NOT NULL, ENGINE_LIST_ID INTEGER NOT NULL, PID INTEGER NOT NULL UNIQUE, "
    "NAME TEXT NOT NULL, HASH TEXT NOT NULL, PRIMARY KEY(ENGINE_UUID, ENGINE_LIST_ID));"
    "CREATE TABLE IF NOT EXISTS DISKOS_ENGINE_PLAYLIST_OWNED("
    "PID INTEGER PRIMARY KEY, DELETED INTEGER NOT NULL DEFAULT 0);";

#define STAMP_KEY "engine_playlists_stamp"

static sqlite3_stmt *prep(sqlite3 *d, const char *what, const char *sql){
    sqlite3_stmt *st = NULL;
    if(!d){ fprintf(stderr, "engineplaylists: %s: no database\n", what); return NULL; }
    if(sqlite3_prepare_v2(d, sql, -1, &st, NULL) != SQLITE_OK){
        fprintf(stderr, "engineplaylists: %s prepare: %s\n", what, sqlite3_errmsg(d));
        return NULL;
    }
    return st;
}

/* Step a statement that returns no rows; finalizes it. Returns 1 on DONE. */
static int run(sqlite3 *d, sqlite3_stmt *st, const char *what){
    int rc = sqlite3_step(st);
    if(rc != SQLITE_DONE) fprintf(stderr, "engineplaylists: %s step: %s\n", what, sqlite3_errmsg(d));
    sqlite3_finalize(st);
    return rc == SQLITE_DONE;
}

static char *dup_col(sqlite3_stmt *st, int c){
    const unsigned char *t = sqlite3_column_text(st, c);
    return strdup(t ? (const char *)t : "");
}

void epl_idents_free(epl_ident *v, size_t n){
    if(!v) return;
    for(size_t i = 0; i < n; i++){ free(v[i].uuid); free(v[i].name); free(v[i].hash); }
    free(v);
}

int epl_identity_load(sqlite3 *d, epl_ident **out, size_t *n){
    *out = NULL; *n = 0;
    sqlite3_stmt *st = prep(d, "identity_load",
        "SELECT e.ENGINE_UUID,e.ENGINE_LIST_ID,e.PID,e.NAME,e.HASH,"
        "EXISTS(SELECT 1 FROM DISKOS_ENGINE_PLAYLIST_OWNED o WHERE o.PID=e.PID) "
        "FROM DISKOS_ENGINE_PLAYLISTS e ORDER BY e.PID;");
    if(!st) return 0;
    epl_ident *v = NULL; size_t cnt = 0, cap = 0;
    int rc;
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        if(cnt == cap){
            size_t nc = cap ? cap * 2 : 16;
            epl_ident *nv = realloc(v, nc * sizeof *v);
            if(!nv){ fprintf(stderr, "engineplaylists: identity_load: out of memory\n"); goto fail; }
            v = nv; cap = nc;
        }
        epl_ident *e = &v[cnt];
        e->uuid = dup_col(st, 0); e->list_id = sqlite3_column_int64(st, 1); e->pid = (long)sqlite3_column_int64(st, 2);
        e->name = dup_col(st, 3); e->hash = dup_col(st, 4);
        e->owned = sqlite3_column_int(st, 5) != 0;
        cnt++;
        if(!e->uuid || !e->name || !e->hash){ fprintf(stderr, "engineplaylists: identity_load: out of memory\n"); goto fail; }
    }
    if(rc != SQLITE_DONE){ fprintf(stderr, "engineplaylists: identity_load step: %s\n", sqlite3_errmsg(d)); goto fail; }
    sqlite3_finalize(st);
    *out = v; *n = cnt;
    return 1;
fail:
    sqlite3_finalize(st);
    epl_idents_free(v, cnt);
    return 0;
}

int epl_identity_put(sqlite3 *d, const char *uuid, int64_t list_id, long pid, const char *name, const char *hash){
    if(!uuid || !name || !hash){ fprintf(stderr, "engineplaylists: identity_put refused: missing argument\n"); return 0; }
    sqlite3_stmt *st = prep(d, "identity_put",
        "INSERT OR REPLACE INTO DISKOS_ENGINE_PLAYLISTS(ENGINE_UUID,ENGINE_LIST_ID,PID,NAME,HASH) VALUES(?1,?2,?3,?4,?5);");
    if(!st) return 0;
    sqlite3_bind_text(st, 1, uuid, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, (sqlite3_int64)list_id);
    sqlite3_bind_int64(st, 3, (sqlite3_int64)pid);
    sqlite3_bind_text(st, 4, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, hash, -1, SQLITE_TRANSIENT);
    return run(d, st, "identity_put");
}

int epl_identity_update(sqlite3 *d, long pid, const char *name, const char *hash){
    if(!name || !hash){ fprintf(stderr, "engineplaylists: identity_update refused: missing argument\n"); return 0; }
    sqlite3_stmt *st = prep(d, "identity_update", "UPDATE DISKOS_ENGINE_PLAYLISTS SET NAME=?2, HASH=?3 WHERE PID=?1;");
    if(!st) return 0;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)pid);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, hash, -1, SQLITE_TRANSIENT);
    if(!run(d, st, "identity_update")) return 0;
    return sqlite3_changes(d) == 1;
}

int epl_identity_drop(sqlite3 *d, const char *uuid, int64_t list_id){
    if(!uuid){ fprintf(stderr, "engineplaylists: identity_drop refused: no uuid\n"); return 0; }
    sqlite3_stmt *st = prep(d, "identity_drop", "DELETE FROM DISKOS_ENGINE_PLAYLISTS WHERE ENGINE_UUID=?1 AND ENGINE_LIST_ID=?2;");
    if(!st) return 0;
    sqlite3_bind_text(st, 1, uuid, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, (sqlite3_int64)list_id);
    return run(d, st, "identity_drop");
}

int epl_identity_drop_pid(sqlite3 *d, long pid){
    sqlite3_stmt *st = prep(d, "identity_drop_pid", "DELETE FROM DISKOS_ENGINE_PLAYLISTS WHERE PID=?1;");
    if(!st) return 0;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)pid);
    return run(d, st, "identity_drop_pid");
}

int epl_is_engine(sqlite3 *d, long pid){
    sqlite3_stmt *st = prep(d, "is_engine", "SELECT EXISTS(SELECT 1 FROM DISKOS_ENGINE_PLAYLISTS WHERE PID=?1);");
    if(!st) return -1;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)pid);
    int rc = sqlite3_step(st), r = -1;
    if(rc == SQLITE_ROW) r = sqlite3_column_int(st, 0) != 0;
    else fprintf(stderr, "engineplaylists: is_engine step: %s\n", sqlite3_errmsg(d));
    sqlite3_finalize(st);
    return r;
}

static int exists_pid(sqlite3 *d, const char *what, const char *sql, long pid){
    sqlite3_stmt *st = prep(d, what, sql);
    if(!st) return -1;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)pid);
    int rc = sqlite3_step(st), r = -1;
    if(rc == SQLITE_ROW) r = sqlite3_column_int(st, 0) != 0;
    else fprintf(stderr, "engineplaylists: %s step: %s\n", what, sqlite3_errmsg(d));
    sqlite3_finalize(st);
    return r;
}
int epl_is_owned(sqlite3 *d, long pid){
    return exists_pid(d, "is_owned", "SELECT EXISTS(SELECT 1 FROM DISKOS_ENGINE_PLAYLIST_OWNED WHERE PID=?1);", pid);
}
int epl_is_readonly(sqlite3 *d, long pid){
    return exists_pid(d, "is_readonly", "SELECT EXISTS(SELECT 1 FROM DISKOS_ENGINE_PLAYLISTS e WHERE e.PID=?1) "
                      "AND NOT EXISTS(SELECT 1 FROM DISKOS_ENGINE_PLAYLIST_OWNED o WHERE o.PID=?1);", pid);
}
int epl_owned_mark(sqlite3 *d, long pid){
    sqlite3_stmt *st = prep(d, "owned_mark", "INSERT OR IGNORE INTO DISKOS_ENGINE_PLAYLIST_OWNED(PID,DELETED) VALUES(?1,0);");
    if(!st) return 0;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)pid);
    return run(d, st, "owned_mark");
}
int epl_owned_tombstone(sqlite3 *d, long pid){
    sqlite3_stmt *st = prep(d, "owned_tombstone", "UPDATE DISKOS_ENGINE_PLAYLIST_OWNED SET DELETED=1 WHERE PID=?1;");
    if(!st) return 0;
    sqlite3_bind_int64(st, 1, (sqlite3_int64)pid);
    if(!run(d, st, "owned_tombstone")) return 0;
    return sqlite3_changes(d) == 1;
}

long long epl_max_pid(sqlite3 *d, int *ok){
    int dummy; if(!ok) ok = &dummy;
    *ok = 0;
    sqlite3_stmt *st = prep(d, "max_pid", "SELECT COALESCE(MAX(PID),0) FROM DISKOS_ENGINE_PLAYLISTS;");
    if(!st) return 0;
    long long v = 0;
    int rc = sqlite3_step(st);
    if(rc == SQLITE_ROW){ v = sqlite3_column_int64(st, 0); *ok = 1; }
    else fprintf(stderr, "engineplaylists: max_pid step: %s\n", sqlite3_errmsg(d));
    sqlite3_finalize(st);
    return v;
}

/* ---- stamp ---- */
int epl_stamp_get(sqlite3 *d, char *out, size_t cap){
    if(!out || cap == 0){ fprintf(stderr, "engineplaylists: stamp_get refused: no buffer\n"); return -1; }
    out[0] = 0;
    sqlite3_stmt *st = prep(d, "stamp_get", "SELECT V FROM DISKOS_ENGINE_META WHERE K=?1;");
    if(!st) return -1;
    sqlite3_bind_text(st, 1, STAMP_KEY, -1, SQLITE_STATIC);
    int rc = sqlite3_step(st), r = -1;
    if(rc == SQLITE_ROW){
        const unsigned char *t = sqlite3_column_text(st, 0);
        snprintf(out, cap, "%s", t ? (const char *)t : "");
        r = 1;
    } else if(rc == SQLITE_DONE) r = 0;
    else fprintf(stderr, "engineplaylists: stamp_get step: %s\n", sqlite3_errmsg(d));
    sqlite3_finalize(st);
    return r;
}

int epl_stamp_set(sqlite3 *d, const char *stamp){
    if(!stamp){ fprintf(stderr, "engineplaylists: stamp_set refused: no stamp\n"); return 0; }
    sqlite3_stmt *st = prep(d, "stamp_set",
        "INSERT INTO DISKOS_ENGINE_META(K,V) VALUES(?1,?2) ON CONFLICT(K) DO UPDATE SET V=excluded.V;");
    if(!st) return 0;
    sqlite3_bind_text(st, 1, STAMP_KEY, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, stamp, -1, SQLITE_TRANSIENT);
    return run(d, st, "stamp_set");
}

/* ---- plan decision ---- */
static void op_free(epl_op *o){
    free(o->uuid); free(o->name);
    if(o->paths) for(size_t i = 0; i < o->npaths; i++) free(o->paths[i]);
    free(o->paths);
}

void epl_plan_free(epl_plan *p){
    if(!p) return;
    if(p->ops){
        for(size_t i = 0; i < p->nops; i++) op_free(&p->ops[i]);
        free(p->ops);
    }
    memset(p, 0, sizeof *p);
}

static int fill_op(epl_op *o, epl_kind kind, const char *uuid, int64_t list_id, long pid, const epl_list *l){
    memset(o, 0, sizeof *o);
    o->kind = kind; o->list_id = list_id; o->pid = pid;
    o->uuid = strdup(uuid);
    if(!o->uuid) return 0;
    if(!l) return 1;                         /* DELETE: bare */
    o->name = strdup(l->name);
    if(!o->name) return 0;
    snprintf(o->hash, sizeof o->hash, "%s", l->hash);
    if(kind == EPL_RENAME) return 1;         /* name and hash only */
    if(l->npaths){
        o->paths = calloc(l->npaths, sizeof *o->paths);
        if(!o->paths) return 0;
        for(size_t i = 0; i < l->npaths; i++){
            o->paths[i] = strdup(l->paths[i]);
            if(!o->paths[i]){ o->npaths = i; return 0; }
        }
        o->npaths = l->npaths;
    }
    return 1;
}

static int has_pid(const long *pids, size_t np, long pid){
    for(size_t i = 0; i < np; i++) if(pids[i] == pid) return 1;
    return 0;
}

int epl_decide(const char *uuid, const epl_list *lists, size_t nl, const epl_ident *idents, size_t ni,
               const long *pids, size_t np, epl_plan *out){
    memset(out, 0, sizeof *out);
    size_t max = ni + nl;
    if(max == 0) return 1;
    epl_op *ops = calloc(max, sizeof *ops);
    if(!ops){ fprintf(stderr, "engineplaylists: decide: out of memory\n"); return 0; }
    size_t n = 0;
    /* 1. DELETEs: other library, or list gone. */
    for(size_t i = 0; i < ni; i++){
        if(idents[i].owned) continue;   /* diskOS is authoritative for its own mirrors */
        int keep = 0;
        if(!strcmp(idents[i].uuid, uuid))
            for(size_t j = 0; j < nl; j++) if(lists[j].list_id == idents[i].list_id){ keep = 1; break; }
        if(keep) continue;
        if(!fill_op(&ops[n], EPL_DELETE, idents[i].uuid, idents[i].list_id, idents[i].pid, NULL)){ n++; goto oom; }
        n++;
    }
    /* 2-4. Per list, in order. */
    for(size_t j = 0; j < nl; j++){
        const epl_ident *id = NULL;
        for(size_t i = 0; i < ni; i++)
            if(!strcmp(idents[i].uuid, uuid) && idents[i].list_id == lists[j].list_id){ id = &idents[i]; break; }
        if(id && id->owned) continue;   /* outbound sync owns this Engine row */
        epl_kind k; long pid = 0;
        if(!id || !has_pid(pids, np, id->pid)) k = EPL_CREATE;
        else {
            pid = id->pid;
            if(strcmp(id->hash, lists[j].hash)) k = EPL_REPLACE;
            else if(strcmp(id->name, lists[j].name)) k = EPL_RENAME;
            else continue;
        }
        if(!fill_op(&ops[n], k, uuid, lists[j].list_id, pid, &lists[j])){ n++; goto oom; }
        n++;
    }
    if(n == 0){ free(ops); return 1; }
    out->ops = ops; out->nops = n;
    return 1;
oom:
    fprintf(stderr, "engineplaylists: decide: out of memory\n");
    for(size_t i = 0; i < n; i++) op_free(&ops[i]);
    free(ops);
    memset(out, 0, sizeof *out);
    return 0;
}

/* ---- apply gate ---- */
epl_gate epl_apply_gate(int local, int scanning, uint64_t gen_now, uint64_t gen_plan, long open_pid, long op_pid){
    if(!local || scanning || gen_now != gen_plan) return EPL_ABANDON;
    if(op_pid > 0 && op_pid == open_pid) return EPL_SKIP_OP;
    return EPL_GO;
}

/* ---- worker side: Engine library into a plan ---- */
#define EPL_BUSY_MS   2000
#define EPL_MAX_DEPTH 32
#define EPL_JOIN_CAP  8192

typedef struct { int64_t id, parent, next; char *title; int persisted, seen; } pl_t;
typedef struct { int64_t id, list, track, next; int own; } en_t;     /* own: databaseUuid is the library's */
typedef struct { int64_t id; char *base; const char **paths; size_t n; } kept_t;
typedef struct { int64_t parent, id; size_t idx; } bp_t;

typedef struct {
    const ed_lib *lib;
    pl_t *pl; size_t npl;
    bp_t *byparent;                      /* by (parentListId, id), idx into pl */
    en_t *en; size_t nen;                /* by (listId, id) */
    const char *titles[EPL_MAX_DEPTH];
    kept_t *kept; size_t nkept, capkept;
    size_t entries, foreign, unmatched;
    int oom, warned_zero;
} walk_t;

static int cmp_pl_id(const void *a, const void *b){
    int64_t x = ((const pl_t *)a)->id, y = ((const pl_t *)b)->id;
    return x < y ? -1 : x > y;
}
static int cmp_en_id(const void *a, const void *b){
    int64_t x = ((const en_t *)a)->id, y = ((const en_t *)b)->id;
    return x < y ? -1 : x > y;
}

static void walk_free(walk_t *w){
    for(size_t i = 0; i < w->npl; i++) free(w->pl[i].title);
    for(size_t i = 0; i < w->nkept; i++){ free(w->kept[i].base); free(w->kept[i].paths); }
    free(w->pl); free(w->byparent); free(w->en); free(w->kept);
    memset(w, 0, sizeof *w);
}

static pl_t *pl_find(walk_t *w, int64_t id){
    pl_t key; key.id = id;
    return w->npl ? bsearch(&key, w->pl, w->npl, sizeof key, cmp_pl_id) : NULL;
}

/* lower bound of key in the sorted byparent index */
static size_t lb_parent(const walk_t *w, int64_t parent){
    size_t lo = 0, hi = w->npl;
    while(lo < hi){ size_t m = lo + (hi - lo) / 2; if(w->byparent[m].parent < parent) lo = m + 1; else hi = m; }
    return lo;
}

/* Keep the first occurrence of each path, in order. O(n log n): sort indices by (path, index), mark every later repeat,
 * compact. Returns the new count; on out of memory returns n unchanged and sets *oom. */
typedef struct { const char *path; size_t idx; } pi_t;
static int cmp_pi(const void *a, const void *b){
    const pi_t *x = a, *y = b;
    int c = strcmp(x->path, y->path);
    if(c) return c;
    return x->idx < y->idx ? -1 : x->idx > y->idx;
}
static size_t dedup_paths(const char **paths, size_t n, int *oom){
    if(n < 2) return n;
    pi_t *v = malloc(n * sizeof *v);
    unsigned char *drop = calloc(n, 1);
    if(!v || !drop){ free(v); free(drop); *oom = 1; return n; }
    for(size_t i = 0; i < n; i++){ v[i].path = paths[i]; v[i].idx = i; }
    qsort(v, n, sizeof *v, cmp_pi);
    for(size_t i = 1; i < n; i++) if(!strcmp(v[i].path, v[i - 1].path)) drop[v[i].idx] = 1;
    size_t k = 0;
    for(size_t i = 0; i < n; i++) if(!drop[i]) paths[k++] = paths[i];
    free(v); free(drop);
    return k;
}

/* Entities of one list: order the whole chain, then drop the other library's and the unmatched. Keeps the
 * list when at least one path remains. */
static void visit_list(walk_t *w, const pl_t *p, size_t depth){
    size_t lo = 0, hi = w->nen;
    while(lo < hi){ size_t m = lo + (hi - lo) / 2; if(w->en[m].list < p->id) lo = m + 1; else hi = m; }
    size_t end = lo;
    while(end < w->nen && w->en[end].list == p->id) end++;
    size_t n = end - lo;
    if(n == 0) return;
    epl_link *lk = malloc(n * sizeof *lk);
    int64_t *ord = malloc(n * sizeof *ord);
    const char **paths = malloc(n * sizeof *paths);
    if(!lk || !ord || !paths){ free(lk); free(ord); free(paths); w->oom = 1; return; }
    for(size_t i = 0; i < n; i++){ lk[i].id = w->en[lo + i].id; lk[i].next = w->en[lo + i].next; }
    if(!epl_chain_order(lk, n, ord))
        fprintf(stderr, "engineplaylists: list %lld: entity chain broken, ordered by id\n", (long long)p->id);
    size_t np = 0;
    for(size_t i = 0; i < n; i++){
        en_t key; key.id = ord[i];
        const en_t *e = bsearch(&key, w->en + lo, n, sizeof key, cmp_en_id);
        if(!e) continue;
        if(!e->own){ w->foreign++; continue; }
        const char *path = ed_lib_disc_path(w->lib, e->track);
        if(!path){ w->unmatched++; continue; }
        paths[np++] = path;
    }
    free(lk); free(ord);
    np = dedup_paths(paths, np, &w->oom);   /* a track twice in one list is added once: the fill adds no duplicate check */
    if(w->oom){ free(paths); return; }
    if(np == 0){ free(paths); return; }
    char buf[EPL_JOIN_CAP];
    w->titles[depth - 1] = p->title;
    if(!epl_join_path(w->titles, depth, buf, sizeof buf)){
        fprintf(stderr, "engineplaylists: list %lld skipped: name too long\n", (long long)p->id);
        free(paths);
        return;
    }
    if(w->nkept == w->capkept){
        size_t nc = w->capkept ? w->capkept * 2 : 16;
        kept_t *k = realloc(w->kept, nc * sizeof *k);
        if(!k){ free(paths); w->oom = 1; return; }
        w->kept = k; w->capkept = nc;
    }
    kept_t *k = &w->kept[w->nkept];
    k->id = p->id; k->paths = paths; k->n = np; k->base = strdup(buf);
    if(!k->base){ free(paths); w->oom = 1; return; }
    w->nkept++;
    w->entries += np;
}

/* Depth first from parent, siblings by nextListId. Lists not reached from parent 0 (missing parent,
 * parent cycle) are never seen. */
static void walk(walk_t *w, int64_t parent, size_t depth){
    size_t lo = lb_parent(w, parent), hi = lo;
    while(hi < w->npl && w->byparent[hi].parent == parent) hi++;
    size_t n = hi - lo;
    if(n == 0 || w->oom) return;
    epl_link *lk = malloc(n * sizeof *lk);
    int64_t *ord = malloc(n * sizeof *ord);
    if(!lk || !ord){ free(lk); free(ord); w->oom = 1; return; }
    for(size_t i = 0; i < n; i++){
        const pl_t *c = &w->pl[w->byparent[lo + i].idx];
        lk[i].id = c->id; lk[i].next = c->next;
    }
    if(!epl_chain_order(lk, n, ord))
        fprintf(stderr, "engineplaylists: lists under %lld: sibling chain broken, ordered by id\n", (long long)parent);
    for(size_t i = 0; i < n && !w->oom; i++){
        pl_t *c = pl_find(w, ord[i]);
        if(!c) continue;
        if(c->id == 0){   /* 0 is the root's parent key: entering it would walk the whole tree again */
            c->seen = 1;
            if(!w->warned_zero){ w->warned_zero = 1; fprintf(stderr, "engineplaylists: list 0 skipped: id 0 is the root\n"); }
            continue;
        }
        if(c->seen) continue;   /* each list is visited once */
        c->seen = 1;
        if(depth >= EPL_MAX_DEPTH){
            fprintf(stderr, "engineplaylists: list %lld skipped: nested deeper than %d\n", (long long)c->id, EPL_MAX_DEPTH);
            continue;
        }
        w->titles[depth] = c->title;
        if(c->persisted) visit_list(w, c, depth + 1);
        walk(w, c->id, depth + 1);
    }
    free(lk); free(ord);
}

static int cmp_parent(const void *a, const void *b){
    const bp_t *x = a, *y = b;
    if(x->parent != y->parent) return x->parent < y->parent ? -1 : 1;
    return x->id < y->id ? -1 : x->id > y->id;
}

static int read_playlists(sqlite3 *eng, walk_t *w){
    sqlite3_stmt *st = prep(eng, "read Playlist", "SELECT id, title, parentListId, nextListId, isPersisted FROM Playlist ORDER BY id;");
    if(!st) return 0;
    size_t cap = 0;
    int rc;
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        if(w->npl == cap){
            size_t nc = cap ? cap * 2 : 64;
            pl_t *q = realloc(w->pl, nc * sizeof *q);
            if(!q){ sqlite3_finalize(st); return 0; }
            w->pl = q; cap = nc;
        }
        pl_t *p = &w->pl[w->npl];
        memset(p, 0, sizeof *p);
        p->id = sqlite3_column_int64(st, 0);
        p->parent = sqlite3_column_int64(st, 2);   /* NULL reads as 0 */
        p->next = sqlite3_column_int64(st, 3);
        p->persisted = sqlite3_column_type(st, 4) == SQLITE_NULL || sqlite3_column_int(st, 4) != 0;
        if(sqlite3_column_type(st, 1) != SQLITE_NULL && !(p->title = dup_col(st, 1))){ sqlite3_finalize(st); return 0; }
        w->npl++;
    }
    if(rc != SQLITE_DONE) fprintf(stderr, "engineplaylists: read Playlist step: %s\n", sqlite3_errmsg(eng));
    sqlite3_finalize(st);
    return rc == SQLITE_DONE;
}

static int read_entities(sqlite3 *eng, const char *uuid, walk_t *w){
    sqlite3_stmt *st = prep(eng, "read PlaylistEntity",
        "SELECT id, listId, trackId, databaseUuid, nextEntityId FROM PlaylistEntity ORDER BY listId, id;");
    if(!st) return 0;
    size_t cap = 0;
    int rc;
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        if(w->nen == cap){
            size_t nc = cap ? cap * 2 : 256;
            en_t *q = realloc(w->en, nc * sizeof *q);
            if(!q){ sqlite3_finalize(st); return 0; }
            w->en = q; cap = nc;
        }
        en_t *e = &w->en[w->nen++];
        const char *u = (const char *)sqlite3_column_text(st, 3);
        e->id = sqlite3_column_int64(st, 0);
        e->list = sqlite3_column_int64(st, 1);
        e->track = sqlite3_column_int64(st, 2);
        e->next = sqlite3_column_int64(st, 4);      /* NULL reads as 0 */
        e->own = u && !strcmp(u, uuid);
    }
    if(rc != SQLITE_DONE) fprintf(stderr, "engineplaylists: read PlaylistEntity step: %s\n", sqlite3_errmsg(eng));
    sqlite3_finalize(st);
    return rc == SQLITE_DONE;
}

typedef struct { long id; char *name; } dname_t;

/* PLAYLIST_INFO: every PID, and the names of the playlists that are not Engine's. A missing table means none. */
static int read_disc_playlists(sqlite3 *d, const epl_ident *ids, size_t ni, long **pids, size_t *np, char ***names, size_t *nn){
    *pids = NULL; *np = 0; *names = NULL; *nn = 0;
    sqlite3_stmt *st = prep(d, "PLAYLIST_INFO exists", "SELECT 1 FROM sqlite_master WHERE type='table' AND name='PLAYLIST_INFO';");
    if(!st) return 0;
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if(rc == SQLITE_DONE) return 1;
    if(rc != SQLITE_ROW){ fprintf(stderr, "engineplaylists: PLAYLIST_INFO exists step: %s\n", sqlite3_errmsg(d)); return 0; }
    st = prep(d, "read PLAYLIST_INFO", "SELECT ID, NAME FROM PLAYLIST_INFO;");
    if(!st) return 0;
    size_t cap = 0;
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        if(*np == cap){
            size_t nc = cap ? cap * 2 : 32;
            long *a = realloc(*pids, nc * sizeof *a);
            if(!a) goto fail;
            *pids = a;
            char **b = realloc(*names, nc * sizeof *b);
            if(!b) goto fail;
            *names = b; cap = nc;
        }
        long id = (long)sqlite3_column_int64(st, 0);
        (*pids)[(*np)++] = id;
        int own = 0;
        for(size_t i = 0; i < ni; i++) if(ids[i].pid == id){ own = 1; break; }
        if(!own){
            char *nm = dup_col(st, 1);
            if(!nm) goto fail;
            (*names)[(*nn)++] = nm;
        }
    }
    if(rc != SQLITE_DONE){ fprintf(stderr, "engineplaylists: read PLAYLIST_INFO step: %s\n", sqlite3_errmsg(d)); goto fail; }
    sqlite3_finalize(st);
    return 1;
fail:
    sqlite3_finalize(st);
    free(*pids); *pids = NULL; *np = 0;
    for(size_t i = 0; i < *nn; i++) free((*names)[i]);
    free(*names); *names = NULL; *nn = 0;
    return 0;
}

static int open_song_db(const char *path, sqlite3 **out){
    sqlite3 *d = NULL;
    int rc = sqlite3_open_v2(path, &d, SQLITE_OPEN_READWRITE, NULL);
    if(rc == SQLITE_OK){
        sqlite3_busy_timeout(d, EPL_BUSY_MS);
        if((rc = sqlite3_exec(d, ED_DISC_DDL, 0, 0, 0)) == SQLITE_OK) rc = sqlite3_exec(d, EPL_DISC_DDL, 0, 0, 0);
    }
    if(rc != SQLITE_OK){
        fprintf(stderr, "engineplaylists: song.db: %s\n", d ? sqlite3_errmsg(d) : sqlite3_errstr(rc));
        int busy = (rc & 0xff) == SQLITE_BUSY || (rc & 0xff) == SQLITE_LOCKED;
        sqlite3_close(d);
        return busy ? 2 : 0;
    }
    *out = d;
    return 1;
}

static void log_oom(void){ fprintf(stderr, "engineplaylists: out of memory\n"); }

typedef struct { size_t lists, entries, foreign, unmatched, ops[4]; } epl_counts;

static ed_result prepare_run(const ed_config *cfg, epl_plan *out, epl_counts *ct){
    if(!out) return ED_ERROR;
    memset(out, 0, sizeof *out);
    if(!cfg || !cfg->disc_db || !cfg->card_root){ fprintf(stderr, "engineplaylists: refused: incomplete config\n"); return ED_ERROR; }
    sqlite3 *disc = NULL;
    int o = open_song_db(cfg->disc_db, &disc);
    if(o != 1) return o == 2 ? ED_BUSY : ED_ERROR;

    ed_result res = ED_ERROR;
    ed_lib *lib = NULL;
    walk_t w; memset(&w, 0, sizeof w);
    epl_ident *ids = NULL; size_t ni = 0;
    long *pids = NULL; size_t np = 0;
    char **dnames = NULL; size_t nd = 0;
    epl_name_in *nin = NULL; epl_list *lists = NULL;
    char stamp[EPL_STAMP_MAX], old[EPL_STAMP_MAX];

    res = ed_stamp_now(cfg, disc, stamp, sizeof stamp);
    if(res != ED_OK) goto done;
    res = ED_ERROR;
    int g = epl_stamp_get(disc, old, sizeof old);
    if(g < 0) goto done;
    if(g == 1 && !strcmp(old, stamp)){ res = ED_UNCHANGED; goto done; }

    if((res = ed_lib_open(cfg, &lib)) != ED_OK) goto done;
    res = ED_ERROR;
    sqlite3 *eng = ed_lib_engine(lib);
    {
        static const char *const pcols[] = { "id", "title", "parentListId", "nextListId", "isPersisted" };
        static const char *const ecols[] = { "id", "listId", "trackId", "databaseUuid", "nextEntityId" };
        const char *miss = NULL; int rc;
        int h = ed_has_cols(eng, "PRAGMA table_info(Playlist);", pcols, 5, &miss, &rc);
        if(h < 0){ fprintf(stderr, "engineplaylists: Playlist columns: %s\n", sqlite3_errmsg(eng)); goto done; }
        if(!h){ fprintf(stderr, "engineplaylists: refused: Engine Playlist has no %s column\n", miss); res = ED_UNSUPPORTED; goto done; }
        h = ed_has_cols(eng, "PRAGMA table_info(PlaylistEntity);", ecols, 5, &miss, &rc);
        if(h < 0){ fprintf(stderr, "engineplaylists: PlaylistEntity columns: %s\n", sqlite3_errmsg(eng)); goto done; }
        if(!h){ fprintf(stderr, "engineplaylists: refused: Engine PlaylistEntity has no %s column\n", miss); res = ED_UNSUPPORTED; goto done; }
    }
    w.lib = lib;
    if(!read_playlists(eng, &w) || !read_entities(eng, ed_lib_uuid(lib), &w)){ log_oom(); goto done; }
    if(w.npl){
        if(!(w.byparent = malloc(w.npl * sizeof *w.byparent))){ log_oom(); goto done; }
        for(size_t i = 0; i < w.npl; i++){ w.byparent[i].parent = w.pl[i].parent; w.byparent[i].id = w.pl[i].id; w.byparent[i].idx = i; }
        qsort(w.byparent, w.npl, sizeof *w.byparent, cmp_parent);
    }
    walk(&w, 0, 0);
    if(w.oom){ log_oom(); goto done; }
    for(size_t i = 0; i < w.npl; i++)
        if(!w.pl[i].seen) fprintf(stderr, "engineplaylists: list %lld skipped: missing parent or parent cycle\n", (long long)w.pl[i].id);

    if(!epl_identity_load(disc, &ids, &ni)) goto done;
    if(!read_disc_playlists(disc, ids, ni, &pids, &np, &dnames, &nd)){ log_oom(); goto done; }

    size_t nl = w.nkept;
    if(nl){
        nin = calloc(nl, sizeof *nin);
        lists = calloc(nl, sizeof *lists);
        if(!nin || !lists){ log_oom(); goto done; }
        for(size_t i = 0; i < nl; i++){ nin[i].list_id = w.kept[i].id; nin[i].base = w.kept[i].base; }
        epl_make_names(nin, nl, (const char *const *)dnames, nd);
        for(size_t i = 0; i < nl; i++){
            lists[i].list_id = w.kept[i].id;
            lists[i].name = nin[i].name;
            lists[i].paths = (char **)w.kept[i].paths;
            lists[i].npaths = w.kept[i].n;
            epl_hash_paths((const char *const *)w.kept[i].paths, w.kept[i].n, lists[i].hash);
        }
    }
    if(!epl_decide(ed_lib_uuid(lib), lists, nl, ids, ni, pids, np, out)){ log_oom(); goto done; }

    ct->lists = nl; ct->entries = w.entries; ct->foreign = w.foreign; ct->unmatched = w.unmatched;
    for(size_t i = 0; i < out->nops; i++) ct->ops[out->ops[i].kind]++;

    /* The read transaction on Engine ends before the song.db write. */
    ed_lib_close(lib); lib = NULL;
    if(out->nops == 0){
        if(!epl_stamp_set(disc, stamp)){ epl_plan_free(out); goto done; }
    } else snprintf(out->stamp, sizeof out->stamp, "%s", stamp);
    res = ED_OK;
done:
    if(res != ED_OK) epl_plan_free(out);
    ed_lib_close(lib);
    walk_free(&w);
    epl_idents_free(ids, ni);
    free(pids);
    for(size_t i = 0; i < nd; i++) free(dnames[i]);
    free(dnames); free(nin); free(lists);
    sqlite3_close(disc);
    return res;
}

ed_result epl_prepare(const ed_config *cfg, epl_plan *out){
    static const char *const names[] = { "ok", "no library", "unchanged", "unsupported", "no space",
                                         "backup failed", "busy", "aborted", "error" };
    epl_counts ct;
    memset(&ct, 0, sizeof ct);
    ed_result r = prepare_run(cfg, out, &ct);
    fprintf(stderr, "engineplaylists: plan %s: lists %zu, entries %zu, foreign %zu, unmatched %zu, ops %zu/%zu/%zu/%zu\n",
            (unsigned)r < sizeof names / sizeof names[0] ? names[r] : "?", ct.lists, ct.entries, ct.foreign, ct.unmatched,
            ct.ops[EPL_CREATE], ct.ops[EPL_REPLACE], ct.ops[EPL_RENAME], ct.ops[EPL_DELETE]);
    return r;
}

/* ---- diskOS-owned playlists -> Engine ---------------------------------
 * The owner row is the durable outbox. An identity is allocated and committed to song.db before the Engine
 * INSERT, using an explicit Engine list id. If the Engine transaction then fails, the same id is retried rather
 * than creating a duplicate. After a successful Engine commit, NAME/HASH are advanced; failure there is harmless:
 * the next pass compares the actual Engine row and only repeats the idempotent final stamp. */
typedef struct { char *path; int64_t id; } owned_track;
typedef struct {
    long pid; int deleted, mapped, remap, changed, unresolved, finish;
    int64_t list_id; char local[EPL_NAME_MAX+1], engine[EPL_NAME_MAX+1], hash[EPL_HASH_LEN+1];
    char old_engine[EPL_NAME_MAX+1], old_hash[EPL_HASH_LEN+1];
    int64_t *tracks; size_t ntracks, captracks;
} owned_list;

static int owned_track_cmp(const void *a, const void *b){ return strcmp(((const owned_track*)a)->path, ((const owned_track*)b)->path); }
static int owned_track_key(const void *a, const void *b){ return strcmp((const char*)a, ((const owned_track*)b)->path); }
static void owned_free(owned_list *v, size_t n){ if(v){ for(size_t i=0;i<n;i++) free(v[i].tracks); free(v); } }
static void trackmap_free(owned_track *v, size_t n){ if(v){ for(size_t i=0;i<n;i++) free(v[i].path); free(v); } }

static int owned_push_track(owned_list *o, int64_t id){
    for(size_t i=0;i<o->ntracks;i++) if(o->tracks[i]==id) return 1; /* Engine forbids duplicate tracks in one list */
    if(o->ntracks==o->captracks){ size_t c=o->captracks?o->captracks*2:16; int64_t *p=realloc(o->tracks,c*sizeof *p); if(!p)return 0; o->tracks=p;o->captracks=c; }
    o->tracks[o->ntracks++]=id; return 1;
}
static void owned_hash(owned_list *o){
    uint64_t h=0xcbf29ce484222325ULL;
    for(const unsigned char *p=(const unsigned char*)o->engine;*p;p++){h^=*p;h*=0x100000001b3ULL;}
    h^='\n';h*=0x100000001b3ULL;
    for(size_t i=0;i<o->ntracks;i++) for(int b=0;b<8;b++){h^=(unsigned char)((uint64_t)o->tracks[i]>>(b*8));h*=0x100000001b3ULL;}
    snprintf(o->hash,sizeof o->hash,"%016llx",(unsigned long long)h);
}
static int title_used(sqlite3 *eng, const owned_list *v, size_t done, int64_t self, const char *name){
    sqlite3_stmt *st=NULL; int used=1;
    if(sqlite3_prepare_v2(eng,"SELECT EXISTS(SELECT 1 FROM Playlist WHERE parentListId=0 AND title=?1 AND id<>?2);",-1,&st,NULL)==SQLITE_OK){
        sqlite3_bind_text(st,1,name,-1,SQLITE_STATIC); sqlite3_bind_int64(st,2,self);
        if(sqlite3_step(st)==SQLITE_ROW) used=sqlite3_column_int(st,0)!=0;
        sqlite3_finalize(st);
    }
    for(size_t i=0;i<done&&!used;i++) if(v[i].list_id!=self&&!strcmp(v[i].engine,name)) used=1;
    return used;
}
static void owned_engine_name(sqlite3 *eng, owned_list *v, size_t i){
    snprintf(v[i].engine,sizeof v[i].engine,"%s",v[i].local);
    /* Engine playlist titles use ';' as a structural separator in libdjinterop. Keep the local
     * diskOS name untouched, but make the mirrored root title safe. */
    for(char *p=v[i].engine;*p;p++) if(*p==';') *p='-';
    if(!title_used(eng,v,i,v[i].mapped?v[i].list_id:-1,v[i].engine)) return;
    char suffix[40]; snprintf(suffix,sizeof suffix," (diskOS %ld)",v[i].pid);
    size_t sl=strlen(suffix); epl_utf8_cut(v[i].engine,EPL_NAME_MAX-sl);
    strncat(v[i].engine,suffix,sizeof v[i].engine-strlen(v[i].engine)-1);
}
static int owned_actual_matches(sqlite3 *eng, const char *uuid, const owned_list *o){
    sqlite3_stmt *st=NULL; int exists=0;
    if(sqlite3_prepare_v2(eng,"SELECT title,parentListId FROM Playlist WHERE id=?1;",-1,&st,NULL)!=SQLITE_OK) return 0;
    sqlite3_bind_int64(st,1,o->list_id);
    if(sqlite3_step(st)==SQLITE_ROW){ const char *t=(const char*)sqlite3_column_text(st,0); exists=t&&!strcmp(t,o->engine)&&sqlite3_column_int64(st,1)==0; }
    sqlite3_finalize(st); if(!exists)return 0;
    typedef struct { epl_link link; int64_t track; char *uuid; } erow;
    erow *r=NULL; size_t n=0,cap=0; int rc;
    if(sqlite3_prepare_v2(eng,"SELECT id,IFNULL(nextEntityId,0),trackId,IFNULL(databaseUuid,'') FROM PlaylistEntity WHERE listId=?1 ORDER BY id;",-1,&st,NULL)!=SQLITE_OK)return 0;
    sqlite3_bind_int64(st,1,o->list_id);
    while((rc=sqlite3_step(st))==SQLITE_ROW){
        if(n==cap){size_t c=cap?cap*2:16;erow*p=realloc(r,c*sizeof*p);if(!p){rc=SQLITE_NOMEM;break;}r=p;cap=c;}
        r[n].link.id=sqlite3_column_int64(st,0);r[n].link.next=sqlite3_column_int64(st,1);r[n].track=sqlite3_column_int64(st,2);
        const char *u=(const char*)sqlite3_column_text(st,3);r[n].uuid=strdup(u?u:"");if(!r[n].uuid){rc=SQLITE_NOMEM;break;}n++;
    }
    sqlite3_finalize(st); int same=rc==SQLITE_DONE&&n==o->ntracks;
    int64_t *ord=n?malloc(n*sizeof*ord):NULL; if(n&&!ord)same=0;
    if(same&&n){ epl_link *ln=malloc(n*sizeof*ln); if(!ln)same=0; else {for(size_t i=0;i<n;i++)ln[i]=r[i].link;if(!epl_chain_order(ln,n,ord))same=0;free(ln);} }
    for(size_t k=0;same&&k<n;k++){
        size_t lo=0,hi=n;
        while(lo<hi){size_t m=lo+(hi-lo)/2;if(r[m].link.id<ord[k])lo=m+1;else hi=m;}
        if(lo==n||r[lo].link.id!=ord[k]||r[lo].track!=o->tracks[k]||strcmp(r[lo].uuid,uuid))same=0;
    }
    for(size_t i=0;i<n;i++) free(r[i].uuid);
    free(r);
    free(ord);
    return same;
}

static int owned_open_disc(const ed_config *cfg, sqlite3 **out){
    *out=NULL; sqlite3 *d=NULL; int rc=sqlite3_open_v2(cfg->disc_db,&d,SQLITE_OPEN_READWRITE,NULL);
    if(rc==SQLITE_OK){sqlite3_busy_timeout(d,1000);rc=sqlite3_exec(d,ED_DISC_DDL,0,0,0);if(rc==SQLITE_OK)rc=sqlite3_exec(d,EPL_DISC_DDL,0,0,0);}
    if(rc!=SQLITE_OK){sqlite3_close(d);return 0;}*out=d;return 1;
}
static int owned_map_commit(const ed_config *cfg,const char *uuid,owned_list *v,size_t n){
    sqlite3*d=NULL;if(!owned_open_disc(cfg,&d))return 0;
    int ok=sqlite3_exec(d,"BEGIN IMMEDIATE;",0,0,0)==SQLITE_OK;
    for(size_t i=0;ok&&i<n;i++)if(v[i].remap){
        ok=epl_identity_drop_pid(d,v[i].pid)&&epl_identity_put(d,uuid,v[i].list_id,v[i].pid,v[i].engine,"");
    }
    if(ok)ok=sqlite3_exec(d,"COMMIT;",0,0,0)==SQLITE_OK;
    if(!ok&&!sqlite3_get_autocommit(d)) sqlite3_exec(d,"ROLLBACK;",0,0,0);
    sqlite3_close(d);
    return ok;
}
static int owned_finish_commit(const ed_config *cfg,owned_list *v,size_t n){
    sqlite3*d=NULL;if(!owned_open_disc(cfg,&d))return 0;
    int ok=sqlite3_exec(d,"BEGIN IMMEDIATE;",0,0,0)==SQLITE_OK;
    for(size_t i=0;ok&&i<n;i++){
        if(v[i].deleted){
            ok=epl_identity_drop_pid(d,v[i].pid);
            sqlite3_stmt*st=NULL;if(ok&&sqlite3_prepare_v2(d,"DELETE FROM DISKOS_ENGINE_PLAYLIST_OWNED WHERE PID=?1;",-1,&st,NULL)==SQLITE_OK){sqlite3_bind_int64(st,1,v[i].pid);ok=sqlite3_step(st)==SQLITE_DONE;sqlite3_finalize(st);}else if(ok)ok=0;
        }else if(v[i].finish && !v[i].unresolved) ok=epl_identity_update(d,v[i].pid,v[i].engine,v[i].hash);
    }
    if(ok)ok=sqlite3_exec(d,"COMMIT;",0,0,0)==SQLITE_OK;
    if(!ok&&!sqlite3_get_autocommit(d)) sqlite3_exec(d,"ROLLBACK;",0,0,0);
    sqlite3_close(d);
    return ok;
}
static int engine_exec_owned(sqlite3 *eng,const char *uuid,const owned_list *o){
    sqlite3_stmt *st=NULL;
    if(o->deleted){
        if(sqlite3_prepare_v2(eng,"DELETE FROM PlaylistEntity WHERE listId=?1;",-1,&st,NULL)!=SQLITE_OK)return 0;
        sqlite3_bind_int64(st,1,o->list_id);int ok=sqlite3_step(st)==SQLITE_DONE;sqlite3_finalize(st);if(!ok)return 0;
        if(sqlite3_prepare_v2(eng,"DELETE FROM Playlist WHERE id=?1;",-1,&st,NULL)!=SQLITE_OK)return 0;
        sqlite3_bind_int64(st,1,o->list_id);ok=sqlite3_step(st)==SQLITE_DONE;sqlite3_finalize(st);return ok;
    }
    int exists=0;
    if(sqlite3_prepare_v2(eng,"SELECT EXISTS(SELECT 1 FROM Playlist WHERE id=?1);",-1,&st,NULL)!=SQLITE_OK)return 0;
    sqlite3_bind_int64(st,1,o->list_id);if(sqlite3_step(st)==SQLITE_ROW)exists=sqlite3_column_int(st,0);sqlite3_finalize(st);
    const char *sql=exists?"UPDATE Playlist SET title=?2,isPersisted=1,lastEditTime=strftime('%s','now'),isExplicitlyExported=1 WHERE id=?1;"
                           :"INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId,lastEditTime,isExplicitlyExported) VALUES(?1,?2,0,1,0,strftime('%s','now'),1);";
    if(sqlite3_prepare_v2(eng,sql,-1,&st,NULL)!=SQLITE_OK)return 0;
    sqlite3_bind_int64(st,1,o->list_id);
    sqlite3_bind_text(st,2,o->engine,-1,SQLITE_STATIC);
    int ok=sqlite3_step(st)==SQLITE_DONE;sqlite3_finalize(st);if(!ok)return 0;
    if(sqlite3_prepare_v2(eng,"DELETE FROM PlaylistEntity WHERE listId=?1;",-1,&st,NULL)!=SQLITE_OK)return 0;
    sqlite3_bind_int64(st,1,o->list_id);ok=sqlite3_step(st)==SQLITE_DONE;sqlite3_finalize(st);if(!ok)return 0;
    for(size_t i=0;i<o->ntracks;i++){
        if(sqlite3_prepare_v2(eng,"INSERT INTO PlaylistEntity(listId,trackId,databaseUuid,nextEntityId,membershipReference) VALUES(?1,?2,?3,0,0);",-1,&st,NULL)!=SQLITE_OK)return 0;
        sqlite3_bind_int64(st,1,o->list_id);sqlite3_bind_int64(st,2,o->tracks[i]);sqlite3_bind_text(st,3,uuid,-1,SQLITE_STATIC);
        ok=sqlite3_step(st)==SQLITE_DONE;sqlite3_finalize(st);if(!ok)return 0;int64_t eid=sqlite3_last_insert_rowid(eng);
        if(sqlite3_prepare_v2(eng,"UPDATE PlaylistEntity SET nextEntityId=?2 WHERE listId=?1 AND nextEntityId=0 AND id<>?2;",-1,&st,NULL)!=SQLITE_OK)return 0;
        sqlite3_bind_int64(st,1,o->list_id);sqlite3_bind_int64(st,2,eid);ok=sqlite3_step(st)==SQLITE_DONE;sqlite3_finalize(st);if(!ok)return 0;
    }
    return 1;
}

ed_result epl_owned_sync(const ed_config *cfg){
    if(!cfg||!cfg->disc_db||!cfg->card_root)return ED_ERROR;
    ed_lib *lib=NULL; ed_result res=ed_lib_open(cfg,&lib); if(res!=ED_OK)return res;
    sqlite3 *disc=ed_lib_disc(lib),*eng=ed_lib_engine(lib);
    char uuid[128];
    if(snprintf(uuid,sizeof uuid,"%s",ed_lib_uuid(lib))<0 || strlen(uuid)>=sizeof uuid-1){ed_lib_close(lib);return ED_ERROR;}
    if(sqlite3_exec(disc,EPL_DISC_DDL,0,0,0)!=SQLITE_OK){ed_lib_close(lib);return ED_ERROR;}
    {
        static const char *const pcols[] = {"id","title","parentListId","isPersisted","nextListId","lastEditTime","isExplicitlyExported"};
        static const char *const ecols[] = {"id","listId","trackId","databaseUuid","nextEntityId","membershipReference"};
        const char *missing=NULL; int gate_rc=SQLITE_OK;
        int have=ed_has_cols(eng,"PRAGMA table_info(Playlist);",pcols,7,&missing,&gate_rc);
        if(have<=0){if(have==0)fprintf(stderr,"engineplaylists: outbound refused: Playlist has no %s column\n",missing);ed_lib_close(lib);return have==0?ED_UNSUPPORTED:ED_ERROR;}
        have=ed_has_cols(eng,"PRAGMA table_info(PlaylistEntity);",ecols,6,&missing,&gate_rc);
        if(have<=0){if(have==0)fprintf(stderr,"engineplaylists: outbound refused: PlaylistEntity has no %s column\n",missing);ed_lib_close(lib);return have==0?ED_UNSUPPORTED:ED_ERROR;}
    }
    owned_list *v=NULL;size_t n=0,cap=0;sqlite3_stmt*st=NULL;int rc;
    const char*q="SELECT o.PID,o.DELETED,IFNULL(e.ENGINE_LIST_ID,0),IFNULL(e.ENGINE_UUID,''),IFNULL(p.NAME,''),"
                 "IFNULL(e.NAME,''),IFNULL(e.HASH,'') "
                 "FROM DISKOS_ENGINE_PLAYLIST_OWNED o LEFT JOIN DISKOS_ENGINE_PLAYLISTS e ON e.PID=o.PID "
                 "LEFT JOIN PLAYLIST_INFO p ON p.ID=o.PID ORDER BY o.PID;";
    if(sqlite3_prepare_v2(disc,q,-1,&st,NULL)!=SQLITE_OK){ed_lib_close(lib);return ED_ERROR;}
    while((rc=sqlite3_step(st))==SQLITE_ROW){
        if(n==cap){size_t c=cap?cap*2:8;owned_list*p=realloc(v,c*sizeof*p);if(!p){rc=SQLITE_NOMEM;break;}v=p;cap=c;}
        memset(&v[n],0,sizeof v[n]);v[n].pid=(long)sqlite3_column_int64(st,0);v[n].deleted=sqlite3_column_int(st,1)!=0;v[n].list_id=sqlite3_column_int64(st,2);
        const char*iu=(const char*)sqlite3_column_text(st,3),*nm=(const char*)sqlite3_column_text(st,4);
        v[n].mapped=v[n].list_id>0&&iu&&!strcmp(iu,uuid);v[n].remap=!v[n].mapped;
        snprintf(v[n].local,sizeof v[n].local,"%s",nm?nm:"");
        snprintf(v[n].old_engine,sizeof v[n].old_engine,"%s",sqlite3_column_text(st,5)?(const char*)sqlite3_column_text(st,5):"");
        snprintf(v[n].old_hash,sizeof v[n].old_hash,"%s",sqlite3_column_text(st,6)?(const char*)sqlite3_column_text(st,6):"");
        if(!v[n].deleted&&!v[n].local[0]){rc=SQLITE_CORRUPT;break;}n++;
    }
    sqlite3_finalize(st);st=NULL;if(rc!=SQLITE_DONE){owned_free(v,n);ed_lib_close(lib);return rc==SQLITE_BUSY?ED_BUSY:ED_ERROR;}
    if(!n){owned_free(v,n);ed_lib_close(lib);return ED_UNCHANGED;}
    /* Reverse the ratings match: Disc path -> existing Engine Track id. */
    owned_track *tm=NULL;size_t nt=0,ct=0;
    if(sqlite3_prepare_v2(eng,"SELECT id FROM Track;",-1,&st,NULL)!=SQLITE_OK){owned_free(v,n);ed_lib_close(lib);return ED_ERROR;}
    while((rc=sqlite3_step(st))==SQLITE_ROW){const char*p=ed_lib_disc_path(lib,sqlite3_column_int64(st,0));if(!p)continue;
        if(nt==ct){size_t c=ct?ct*2:256;owned_track*x=realloc(tm,c*sizeof*x);if(!x){rc=SQLITE_NOMEM;break;}tm=x;ct=c;}
        tm[nt].path=strdup(p);tm[nt].id=sqlite3_column_int64(st,0);if(!tm[nt].path){rc=SQLITE_NOMEM;break;}nt++;}
    sqlite3_finalize(st);st=NULL;if(rc!=SQLITE_DONE){trackmap_free(tm,nt);owned_free(v,n);ed_lib_close(lib);return ED_ERROR;}qsort(tm,nt,sizeof*tm,owned_track_cmp);
    int64_t next_id=0;if(sqlite3_prepare_v2(eng,"SELECT COALESCE(MAX(id),0) FROM Playlist;",-1,&st,NULL)==SQLITE_OK){if(sqlite3_step(st)==SQLITE_ROW)next_id=sqlite3_column_int64(st,0);sqlite3_finalize(st);st=NULL;}else{trackmap_free(tm,nt);owned_free(v,n);ed_lib_close(lib);return ED_ERROR;}
    /* A previous pass may have committed the outbox mapping and then lost power before the Engine
     * transaction. Reserve those ids too, even though they are not in Playlist yet. */
    for(size_t i=0;i<n;i++) if(v[i].mapped && v[i].list_id>next_id) next_id=v[i].list_id;
    for(size_t i=0;i<n;i++){
        if(v[i].remap)v[i].list_id=++next_id;
        if(v[i].deleted){v[i].changed=v[i].mapped;v[i].finish=1;continue;}
        owned_engine_name(eng,v,i);
        if(sqlite3_prepare_v2(disc,"SELECT PATH FROM CUSTOM_PLAYLIST WHERE PLAYLIST_ID=?1 ORDER BY ID;",-1,&st,NULL)!=SQLITE_OK){res=ED_ERROR;goto owned_done;}
        sqlite3_bind_int64(st,1,v[i].pid);
        while((rc=sqlite3_step(st))==SQLITE_ROW){const char*p=(const char*)sqlite3_column_text(st,0);owned_track*m=p?bsearch(p,tm,nt,sizeof*tm,owned_track_key):NULL;
            if(!m)v[i].unresolved=1;else if(!owned_push_track(&v[i],m->id)){rc=SQLITE_NOMEM;break;}}
        sqlite3_finalize(st);st=NULL;if(rc!=SQLITE_DONE){res=ED_ERROR;goto owned_done;}owned_hash(&v[i]);
        v[i].changed=v[i].remap||!owned_actual_matches(eng,uuid,&v[i]);
        v[i].finish=!v[i].unresolved&&
                    (strcmp(v[i].old_engine,v[i].engine)||strcmp(v[i].old_hash,v[i].hash));
    }
    trackmap_free(tm,nt);tm=NULL;ed_lib_close(lib);lib=NULL;disc=NULL;eng=NULL;
    int maps=0,writes=0,finishes=0;
    for(size_t i=0;i<n;i++){maps+=v[i].remap;writes+=v[i].changed;finishes+=v[i].finish;}
    if(maps&&!owned_map_commit(cfg,uuid,v,n)){res=ED_BUSY;goto owned_done;}
    if(writes){
        if(cfg->abort_fn&&cfg->abort_fn(cfg->abort_ctx)){res=ED_ABORTED;goto owned_done;}
        if((res=ed_backup_ensure(cfg->card_root,uuid,cfg->abort_fn,cfg->abort_ctx))!=ED_OK)goto owned_done;
        if((res=ed_engine_open_write(cfg,uuid,&eng))!=ED_OK)goto owned_done;
        if(sqlite3_exec(eng,"BEGIN IMMEDIATE;",0,0,0)!=SQLITE_OK){res=ED_BUSY;goto owned_done;}
        int ok=1;for(size_t i=0;ok&&i<n;i++)if(v[i].changed)ok=engine_exec_owned(eng,uuid,&v[i]);
        if(cfg->abort_fn&&cfg->abort_fn(cfg->abort_ctx))ok=0;
        if(ok)ok=sqlite3_exec(eng,"COMMIT;",0,0,0)==SQLITE_OK;
        if(!ok){if(!sqlite3_get_autocommit(eng))sqlite3_exec(eng,"ROLLBACK;",0,0,0);res=ED_ERROR;goto owned_done;}
        sqlite3_close(eng);eng=NULL;
    }
    if(finishes&&!owned_finish_commit(cfg,v,n)){res=ED_BUSY;goto owned_done;}
    res=writes?ED_OK:ED_UNCHANGED;
owned_done:
    if(st)sqlite3_finalize(st);
    if(eng && (!lib || eng!=ed_lib_engine(lib)))sqlite3_close(eng);
    trackmap_free(tm,nt);ed_lib_close(lib);owned_free(v,n);
    fprintf(stderr,"engineplaylists: outbound %d (%zu owned)\n",res,n);return res;
}
