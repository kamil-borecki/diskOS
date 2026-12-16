/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for engineplaylists.c (pure logic: chain order, names, member hash, plan decision; epl_prepare on fixture libraries).
 * Each case runs in a fork()ed child, same harness style as enginedb_test.c. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include "engineplaylists.h"
#include "sqlite3.h"

#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)

static int utf8_valid(const char *s){
    const unsigned char *p = (const unsigned char *)s;
    while(*p){
        int n = *p < 0x80 ? 0 : (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
        if(n < 0) return 0;
        p++;
        for(int i = 0; i < n; i++, p++) if((*p & 0xC0) != 0x80) return 0;
    }
    return 1;
}

static void c_chain_in_order(void){
    epl_link a[] = {{1,2},{3,0},{2,3}};
    int64_t out[3] = {0};
    CHECK(epl_chain_order(a, 3, out) == 1, "valid chain");
    CHECK(out[0] == 1 && out[1] == 2 && out[2] == 3, "order 1,2,3");
    epl_link b[] = {{7,0}};
    int64_t o1[1] = {0};
    CHECK(epl_chain_order(b, 1, o1) == 1 && o1[0] == 7, "single");
    CHECK(epl_chain_order(NULL, 0, NULL) == 1, "empty is ok");
    CASE_DONE();
}

static void c_chain_broken_fallback(void){
    int64_t out[3];
    epl_link cyc[] = {{2,1},{1,2}};
    CHECK(epl_chain_order(cyc, 2, out) == 0 && out[0] == 1 && out[1] == 2, "cycle");
    epl_link two[] = {{2,0},{1,0}};
    CHECK(epl_chain_order(two, 2, out) == 0 && out[0] == 1 && out[1] == 2, "two tails");
    epl_link unr[] = {{3,2},{1,0},{2,3}};
    CHECK(epl_chain_order(unr, 3, out) == 0 && out[0] == 1 && out[1] == 2 && out[2] == 3, "unreached");
    epl_link dang[] = {{2,0},{1,9}};
    CHECK(epl_chain_order(dang, 2, out) == 0 && out[0] == 1 && out[1] == 2, "dangling next");
    epl_link dupn[] = {{3,2},{1,2},{2,0}};
    CHECK(epl_chain_order(dupn, 3, out) == 0 && out[0] == 1 && out[1] == 2 && out[2] == 3, "shared next");
    CASE_DONE();
}

static void c_chain_large(void){
    /* ids descending along the chain: 5000 -> 4999 -> ... -> 1 means item i points to i-1; the head is 5000 and the tail 1 (next 0) */
    enum { N = 5000 };
    static epl_link a[N]; static int64_t out[N];
    for(int i = 0; i < N; i++){ a[i].id = N - i; a[i].next = (N - i) - 1; }
    CHECK(epl_chain_order(a, N, out) == 1, "valid chain");
    for(int i = 0; i < N; i++) CHECK(out[i] == N - i, "order");
    a[N / 2].next = a[N / 2 + 1].next;   /* two items share a next */
    CHECK(epl_chain_order(a, N, out) == 0, "broken");
    for(int i = 0; i < N; i++) CHECK(out[i] == i + 1, "ascending after break");
    CASE_DONE();
}

static void c_utf8_cut(void){
    char s[16];
    strcpy(s, "ab\xC5\x82");
    epl_utf8_cut(s, 3);
    CHECK(strcmp(s, "ab") == 0, "partial char dropped");
    strcpy(s, "abc");
    epl_utf8_cut(s, 3);
    CHECK(strcmp(s, "abc") == 0, "fits unchanged");
    strcpy(s, "ab\xC5\x82");
    epl_utf8_cut(s, 4);
    CHECK(strcmp(s, "ab\xC5\x82") == 0, "whole char kept");
    CASE_DONE();
}

static void c_join_path(void){
    char out[64];
    const char *t1[] = {" DnB ", "Liquid", "Sunday"};
    CHECK(epl_join_path(t1, 3, out, sizeof out) == 1 && strcmp(out, "DnB / Liquid / Sunday") == 0, "joined");
    const char *t2[] = {"", "x"};
    CHECK(epl_join_path(t2, 2, out, sizeof out) == 1 && strcmp(out, "Untitled / x") == 0, "empty is Untitled");
    const char *t3[] = {NULL, " \t "};
    CHECK(epl_join_path(t3, 2, out, sizeof out) == 1 && strcmp(out, "Untitled / Untitled") == 0, "NULL and blank");
    char small[8];
    CHECK(epl_join_path(t1, 3, small, sizeof small) == 0 && small[0] == 0, "does not fit");
    char exact[10]; /* "Untitled" + NUL = 9 */
    const char *t4[] = {""};
    CHECK(epl_join_path(t4, 1, exact, 9) == 1 && strcmp(exact, "Untitled") == 0, "exact fit");
    CHECK(epl_join_path(t4, 1, exact, 8) == 0, "one short");
    CASE_DONE();
}

static void c_names_dup_by_engine_id(void){
    epl_name_in it[3] = {{9,"Mix",""},{4,"Mix",""},{7,"Mix",""}};
    epl_make_names(it, 3, NULL, 0);
    CHECK(strcmp(it[1].name, "Mix") == 0, "id 4 plain");
    CHECK(strcmp(it[2].name, "Mix (2)") == 0, "id 7 (2)");
    CHECK(strcmp(it[0].name, "Mix (3)") == 0, "id 9 (3)");
    CASE_DONE();
}

static void c_names_disc_clash_folded(void){
    const char *disc[] = {"SUNDAY"};
    epl_name_in it[2] = {{9,"Sunday",""},{4,"Sunday",""}};
    epl_make_names(it, 2, disc, 1);
    CHECK(strcmp(it[1].name, "Sunday (Engine)") == 0, "id 4");
    CHECK(strcmp(it[0].name, "Sunday (Engine) (2)") == 0, "id 9");
    CASE_DONE();
}

static void c_names_cut_159(void){
    char big[256], base[256];
    memset(big, 'a', 200); big[200] = 0;
    epl_name_in it[1] = {{1, big, ""}};
    epl_make_names(it, 1, NULL, 0);
    CHECK(strlen(it[0].name) == 159, "200 a cut to 159");

    memset(base, 'a', 150); base[150] = 0;
    strcat(base, "\xC5\xBC\xC5\xBC\xC5\xBC\xC5\xBC"); /* 4 x zdot, 158 bytes total */
    CHECK(strlen(base) == 158, "fixture 158");
    const char *disc[] = {base};
    epl_name_in c[1] = {{1, base, ""}};
    epl_make_names(c, 1, disc, 1);
    char want[200];
    memset(want, 'a', 150); want[150] = 0;
    strcat(want, " (Engine)");
    CHECK(strcmp(c[0].name, want) == 0, "cut to 150 then suffix");
    CHECK(utf8_valid(c[0].name) && strlen(c[0].name) <= 159, "valid, <=159");

    /* multibyte straddling the 159 boundary */
    memset(base, 'a', 158); base[158] = 0;
    strcat(base, "\xC5\xBC");
    epl_name_in d[1] = {{1, base, ""}};
    epl_make_names(d, 1, NULL, 0);
    CHECK(strlen(d[0].name) == 158 && utf8_valid(d[0].name), "partial char dropped");
    CASE_DONE();
}

static void c_names_cut_then_dup(void){
    char b1[256], b2[256];
    memset(b1, 'a', 170); b1[170] = 0;
    memcpy(b2, b1, 171);
    b1[165] = 'x'; b2[165] = 'y';
    epl_name_in it[2] = {{2, b2, ""},{1, b1, ""}};
    epl_make_names(it, 2, NULL, 0);
    CHECK(strlen(it[1].name) == 159, "first is plain 159");
    CHECK(strlen(it[0].name) == 159 && strcmp(it[0].name + 155, " (2)") == 0, "second ends (2), 159");
    CHECK(strncmp(it[0].name, it[1].name, 155) == 0, "same prefix");
    CASE_DONE();
}

static void c_hash_paths(void){
    char h[EPL_HASH_LEN + 1], h2[EPL_HASH_LEN + 1], h3[EPL_HASH_LEN + 1];
    epl_hash_paths(NULL, 0, h);
    CHECK(strcmp(h, "cbf29ce484222325") == 0, "empty is offset basis");
    const char *ab[] = {"a","b"}, *ba[] = {"b","a"}, *j[] = {"ab"};
    epl_hash_paths(ab, 2, h);
    epl_hash_paths(ba, 2, h2);
    CHECK(strcmp(h, h2) != 0, "order matters");
    epl_hash_paths(j, 1, h3);
    CHECK(strcmp(h, h3) != 0, "separator matters");
    epl_hash_paths(ab, 2, h3);
    CHECK(strcmp(h, h3) == 0 && strlen(h) == 16, "deterministic");
    /* FNV-1a of "a\n" computed by hand: */
    const char *one[] = {"a"};
    epl_hash_paths(one, 1, h);
    uint64_t x = 0xcbf29ce484222325ULL;
    x ^= 'a'; x *= 0x100000001b3ULL; x ^= '\n'; x *= 0x100000001b3ULL;
    char want[17]; snprintf(want, sizeof want, "%016llx", (unsigned long long)x);
    CHECK(strcmp(h, want) == 0, "matches reference");
    CASE_DONE();
}

static char g_dbpath[96];

static sqlite3 *fresh(const char *tag, int meta){
    snprintf(g_dbpath, sizeof g_dbpath, "/tmp/epl_test_%d_%s.db", (int)getpid(), tag);
    unlink(g_dbpath);
    sqlite3 *d = NULL;
    CHECK(sqlite3_open(g_dbpath, &d) == SQLITE_OK, "open");
    if(meta) CHECK(sqlite3_exec(d, ED_DISC_DDL, NULL, NULL, NULL) == SQLITE_OK, "ed ddl");
    CHECK(sqlite3_exec(d, EPL_DISC_DDL, NULL, NULL, NULL) == SQLITE_OK, "epl ddl");
    return d;
}

static void done_db(sqlite3 *d){
    sqlite3_close(d);
    unlink(g_dbpath);
}

static long count_rows(sqlite3 *d){
    sqlite3_stmt *st;
    CHECK(sqlite3_prepare_v2(d, "SELECT COUNT(*) FROM DISKOS_ENGINE_PLAYLISTS;", -1, &st, NULL) == SQLITE_OK, "count prep");
    CHECK(sqlite3_step(st) == SQLITE_ROW, "count step");
    long n = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return n;
}

static void c_ddl_idempotent(void){
    sqlite3 *d = NULL;
    CHECK(sqlite3_open(":memory:", &d) == SQLITE_OK, "open");
    for(int i = 0; i < 2; i++){
        CHECK(sqlite3_exec(d, EPL_DISC_DDL, NULL, NULL, NULL) == SQLITE_OK, "epl ddl");
        CHECK(sqlite3_exec(d, ED_DISC_DDL, NULL, NULL, NULL) == SQLITE_OK, "ed ddl");
    }
    sqlite3_close(d);
    CASE_DONE();
}

static void c_identity_roundtrip(void){
    sqlite3 *d = fresh("rt", 0);
    CHECK(epl_identity_put(d, "u", 1, 5, "A", "h1") == 1, "put 1");
    CHECK(epl_identity_put(d, "u", 2, 6, "B", "h2") == 1, "put 2");
    epl_ident *v = NULL; size_t n = 0;
    CHECK(epl_identity_load(d, &v, &n) == 1 && n == 2, "load 2");
    epl_idents_free(v, n);
    CHECK(epl_identity_update(d, 5, "A2", "h3") == 1, "update");
    CHECK(epl_identity_update(d, 77, "x", "y") == 0, "update none");
    CHECK(epl_identity_load(d, &v, &n) == 1 && n == 2, "reload");
    int seen = 0;
    for(size_t i = 0; i < n; i++) if(v[i].pid == 5){
        seen = 1;
        CHECK(!strcmp(v[i].name, "A2") && !strcmp(v[i].hash, "h3") && !strcmp(v[i].uuid, "u") && v[i].list_id == 1, "updated row");
    }
    CHECK(seen, "pid 5 present");
    epl_idents_free(v, n);
    CHECK(epl_is_engine(d, 5) == 1, "5 is engine");
    CHECK(epl_is_engine(d, 3) == 0, "3 is not");
    int ok = 0;
    CHECK(epl_max_pid(d, &ok) == 6 && ok == 1, "max pid");
    CHECK(epl_identity_drop(d, "u", 1) == 1, "drop");
    CHECK(epl_identity_drop_pid(d, 6) == 1, "drop pid");
    CHECK(count_rows(d) == 0, "empty");
    CHECK(epl_identity_drop_pid(d, 99) == 1, "drop pid none");
    CHECK(epl_identity_load(d, &v, &n) == 1 && n == 0 && v == NULL, "empty load");
    epl_idents_free(v, n);
    CHECK(epl_max_pid(d, &ok) == 0 && ok == 1, "max pid empty");
    done_db(d);
    CASE_DONE();
}

static void c_identity_pid_unique(void){
    sqlite3 *d = fresh("uniq", 0);
    CHECK(epl_identity_put(d, "u", 1, 5, "A", "h") == 1, "put 1");
    CHECK(epl_identity_put(d, "u", 2, 5, "B", "h") == 1, "put 2");
    epl_ident *v = NULL; size_t n = 0;
    CHECK(epl_identity_load(d, &v, &n) == 1 && n == 1 && v[0].list_id == 2, "one row, list 2");
    epl_idents_free(v, n);
    done_db(d);
    CASE_DONE();
}

static void c_stamp_roundtrip(void){
    sqlite3 *d = fresh("stamp", 1);
    char buf[EPL_STAMP_MAX];
    CHECK(epl_stamp_get(d, buf, sizeof buf) == 0, "none");
    CHECK(epl_stamp_set(d, "a|b|c") == 1, "set");
    CHECK(epl_stamp_get(d, buf, sizeof buf) == 1 && !strcmp(buf, "a|b|c"), "get");
    CHECK(epl_stamp_set(d, "d") == 1 && epl_stamp_get(d, buf, sizeof buf) == 1 && !strcmp(buf, "d"), "overwrite");
    char small[3];
    CHECK(epl_stamp_get(d, small, sizeof small) == 1 && !strcmp(small, "d"), "small cap");
    done_db(d);
    CASE_DONE();
}

/* ---- plan decision ---- */
static epl_list mklist(int64_t id, char *name, char **paths, size_t np){
    epl_list l = {0};
    l.list_id = id; l.name = name; l.paths = paths; l.npaths = np;
    epl_hash_paths((const char *const *)paths, np, l.hash);
    return l;
}
static epl_ident mkident(char *uuid, int64_t id, long pid, char *name, char *hash){
    epl_ident i = {uuid, id, pid, name, hash, 0};
    return i;
}

static void c_decide_first_import(void){
    char *p[] = {"/a.mp3"};
    epl_list l[] = {mklist(4, "Four", p, 1), mklist(9, "Nine", p, 1)};
    epl_plan pl = {0};
    CHECK(epl_decide("u", l, 2, NULL, 0, NULL, 0, &pl) == 1, "decide");
    CHECK(pl.nops == 2, "2 ops");
    CHECK(pl.ops[0].kind == EPL_CREATE && pl.ops[0].list_id == 4 && pl.ops[0].pid == 0, "create 4");
    CHECK(pl.ops[1].kind == EPL_CREATE && pl.ops[1].list_id == 9 && pl.ops[1].pid == 0, "create 9");
    CHECK(!strcmp(pl.ops[0].name, "Four") && pl.ops[0].npaths == 1 && !strcmp(pl.ops[0].paths[0], "/a.mp3"), "create data");
    CHECK(!strcmp(pl.ops[0].uuid, "u") && !strcmp(pl.ops[0].hash, l[0].hash), "uuid, hash");
    CHECK(pl.ops[0].paths != p && pl.ops[0].paths[0] != p[0], "plan owns copies");
    epl_plan_free(&pl);
    CHECK(pl.ops == NULL && pl.nops == 0, "zeroed");
    epl_plan_free(&pl);
    CASE_DONE();
}

static void c_decide_keep(void){
    char *p[] = {"/a.mp3", "/b.mp3"};
    epl_list l = mklist(4, "Four", p, 2);
    epl_ident id = mkident("u", 4, 12, "Four", l.hash);
    long pids[] = {12};
    epl_plan pl = {0};
    CHECK(epl_decide("u", &l, 1, &id, 1, pids, 1, &pl) == 1 && pl.nops == 0, "no ops");
    epl_plan_free(&pl);
    CASE_DONE();
}

static void c_decide_replace(void){
    char *p[] = {"/a.mp3", "/b.mp3"};
    epl_list l = mklist(4, "Four", p, 2);
    epl_ident id = mkident("u", 4, 12, "Four", "0000000000000000");
    long pids[] = {12};
    epl_plan pl = {0};
    CHECK(epl_decide("u", &l, 1, &id, 1, pids, 1, &pl) == 1 && pl.nops == 1, "one op");
    epl_op *o = &pl.ops[0];
    CHECK(o->kind == EPL_REPLACE && o->pid == 12 && o->list_id == 4, "replace pid 12");
    CHECK(!strcmp(o->name, "Four") && o->npaths == 2 && !strcmp(o->paths[1], "/b.mp3") && !strcmp(o->hash, l.hash), "replace data");
    epl_plan_free(&pl);
    /* an unfinished fill (empty hash) is replaced too */
    id = mkident("u", 4, 12, "Four", "");
    CHECK(epl_decide("u", &l, 1, &id, 1, pids, 1, &pl) == 1 && pl.nops == 1 && pl.ops[0].kind == EPL_REPLACE, "unfinished fill");
    epl_plan_free(&pl);
    CASE_DONE();
}

static void c_decide_rename_only(void){
    char *p[] = {"/a.mp3"};
    epl_list l = mklist(4, "New", p, 1);
    epl_ident id = mkident("u", 4, 12, "Old", l.hash);
    long pids[] = {12};
    epl_plan pl = {0};
    CHECK(epl_decide("u", &l, 1, &id, 1, pids, 1, &pl) == 1 && pl.nops == 1, "one op");
    CHECK(pl.ops[0].kind == EPL_RENAME && pl.ops[0].pid == 12 && pl.ops[0].npaths == 0 && pl.ops[0].paths == NULL, "rename only");
    CHECK(!strcmp(pl.ops[0].name, "New") && !strcmp(pl.ops[0].hash, l.hash), "rename data");
    epl_plan_free(&pl);
    CASE_DONE();
}

static void c_decide_delete_gone(void){
    char *p[] = {"/a.mp3"};
    epl_list l = mklist(4, "Four", p, 1);
    epl_ident id = mkident("u", 7, 15, "Seven", "h");
    long pids[] = {15};
    epl_plan pl = {0};
    CHECK(epl_decide("u", &l, 1, &id, 1, pids, 1, &pl) == 1 && pl.nops == 2, "two ops");
    CHECK(pl.ops[0].kind == EPL_DELETE && pl.ops[0].pid == 15 && pl.ops[0].list_id == 7 && !strcmp(pl.ops[0].uuid, "u"), "delete first");
    CHECK(pl.ops[0].name == NULL && pl.ops[0].paths == NULL && pl.ops[0].npaths == 0 && pl.ops[0].hash[0] == 0, "delete is bare");
    CHECK(pl.ops[1].kind == EPL_CREATE && pl.ops[1].list_id == 4, "then create");
    epl_plan_free(&pl);
    CASE_DONE();
}

static void c_decide_uuid_change(void){
    char *p[] = {"/a.mp3"};
    epl_list l[] = {mklist(1, "One", p, 1), mklist(2, "Two", p, 1)};
    epl_ident ids[] = {mkident("old", 1, 10, "One", l[0].hash), mkident("old", 2, 11, "Two", l[1].hash)};
    long pids[] = {10, 11};
    epl_plan pl = {0};
    CHECK(epl_decide("new", l, 2, ids, 2, pids, 2, &pl) == 1 && pl.nops == 4, "four ops");
    CHECK(pl.ops[0].kind == EPL_DELETE && pl.ops[1].kind == EPL_DELETE, "deletes first");
    CHECK(!strcmp(pl.ops[0].uuid, "old") && pl.ops[0].pid == 10 && pl.ops[1].pid == 11, "old rows");
    CHECK(pl.ops[2].kind == EPL_CREATE && pl.ops[3].kind == EPL_CREATE && !strcmp(pl.ops[2].uuid, "new"), "then creates");
    epl_plan_free(&pl);
    CASE_DONE();
}

static void c_decide_missing_pid(void){
    char *p[] = {"/a.mp3"};
    epl_list l = mklist(4, "Four", p, 1);
    epl_ident id = mkident("u", 4, 12, "Four", l.hash);
    long pids[] = {3};
    epl_plan pl = {0};
    CHECK(epl_decide("u", &l, 1, &id, 1, pids, 1, &pl) == 1 && pl.nops == 1, "one op");
    CHECK(pl.ops[0].kind == EPL_CREATE && pl.ops[0].pid == 0, "recreated");
    epl_plan_free(&pl);
    CASE_DONE();
}

static void c_decide_never_foreign_pid(void){
    char *p[] = {"/a.mp3"}, *q[] = {"/b.mp3"};
    epl_list l[] = {mklist(4, "Four", p, 1), mklist(5, "Five", q, 1)};
    epl_ident id = mkident("u", 4, 12, "Four", "stale");
    long pids[] = {3, 12};
    epl_plan pl = {0};
    CHECK(epl_decide("u", l, 2, &id, 1, pids, 2, &pl) == 1 && pl.nops == 2, "two ops");
    for(size_t i = 0; i < pl.nops; i++) CHECK(pl.ops[i].pid != 3, "no op on foreign pid 3");
    epl_plan_free(&pl);
    /* even when the Engine side vanished entirely */
    CHECK(epl_decide("u", NULL, 0, &id, 1, pids, 2, &pl) == 1 && pl.nops == 1 && pl.ops[0].pid == 12, "only own pid");
    epl_plan_free(&pl);
    CASE_DONE();
}

static void c_decide_skips_owned(void){
    char *p[] = {"/a.mp3"};
    epl_list l = mklist(4, "Changed in Engine", p, 1);
    epl_ident id = mkident("u", 4, 12, "diskOS owns this", "stale");
    id.owned = 1;
    long pids[] = {12};
    epl_plan pl = {0};
    CHECK(epl_decide("u", &l, 1, &id, 1, pids, 1, &pl) == 1 && pl.nops == 0,
          "incoming sync ignores an owned mirror");
    epl_plan_free(&pl);
    CHECK(epl_decide("u", NULL, 0, &id, 1, pids, 1, &pl) == 1 && pl.nops == 0,
          "incoming sync does not delete an owned mirror");
    epl_plan_free(&pl);
    CASE_DONE();
}

static void c_gate_cases(void){
    CHECK(epl_apply_gate(0, 0, 1, 1, 0, 0) == EPL_ABANDON, "not local");
    CHECK(epl_apply_gate(1, 1, 1, 1, 0, 0) == EPL_ABANDON, "scanning");
    CHECK(epl_apply_gate(1, 0, 2, 1, 0, 0) == EPL_ABANDON, "generation");
    CHECK(epl_apply_gate(1, 0, 1, 1, 12, 12) == EPL_SKIP_OP, "open pid");
    CHECK(epl_apply_gate(1, 0, 1, 1, 12, 13) == EPL_GO, "other pid");
    CHECK(epl_apply_gate(1, 0, 1, 1, 0, 0) == EPL_GO, "none open, create");
    CHECK(epl_apply_gate(1, 0, 1, 1, 0, 5) == EPL_GO, "none open");
    CHECK(epl_apply_gate(0, 0, 1, 1, 12, 12) == EPL_ABANDON, "abandon beats skip");
    CASE_DONE();
}

/* ---- epl_prepare (worker side) ---- */
#define CARD_BASE "/tmp/diskos_epltest"
static char g_card[256], g_disc[300];
static ed_config g_cfg;

static void exec_ok(sqlite3 *d, const char *sql){
    char *err = NULL;
    if(sqlite3_exec(d, sql, 0, 0, &err) != SQLITE_OK){
        fprintf(stderr, "    sql failed: %s: %s\n", sql, err ? err : "?");
        sqlite3_free(err); CHECK(0, "exec");
    }
}
static void engine_path(char *out, size_t cap, const char *tail){ snprintf(out, cap, "%s/Engine Library/Database2/%s", g_card, tail); }
static void sql_on(const char *path, const char *sql){
    sqlite3 *d; CHECK(sqlite3_open_v2(path, &d, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK, "open db");
    exec_ok(d, sql); CHECK(sqlite3_close(d) == SQLITE_OK, "close db");
}
static void engine_sql(const char *sql){ char p[600]; engine_path(p, sizeof p, "m.db"); sql_on(p, sql); }
static void disc_sql(const char *sql){ sql_on(g_disc, sql); }

/* Card, song.db and an Engine library (rollback journal) at schema maj.min.pat with uuid "U1" and tracks
 * 1..6 = a..f.mp3 under ../MUZYKA. Tracks 1..5 are on the Disc; track 6 (f.mp3) is not. full = 0 builds
 * Playlist without nextListId. */
static void world(const char *name, int maj, int min, int pat, int full){
    char cmd[1500], p[600];
    snprintf(g_card, sizeof g_card, CARD_BASE "/%s", name);
    snprintf(g_disc, sizeof g_disc, CARD_BASE "/%s.song.db", name);
    snprintf(cmd, sizeof cmd, "rm -rf '%s' '%s' && mkdir -p '%s/Engine Library/Database2'", g_card, g_disc, g_card);
    CHECK(system(cmd) == 0, "card dir");
    engine_path(p, sizeof p, "m.db");
    sqlite3 *d; CHECK(sqlite3_open(p, &d) == SQLITE_OK, "open engine");
    exec_ok(d, "BEGIN");
    exec_ok(d, "CREATE TABLE Information(id INTEGER PRIMARY KEY, uuid TEXT, schemaVersionMajor INTEGER, "
               "schemaVersionMinor INTEGER, schemaVersionPatch INTEGER)");
    snprintf(cmd, sizeof cmd, "INSERT INTO Information VALUES(1,'U1',%d,%d,%d)", maj, min, pat);
    exec_ok(d, cmd);
    exec_ok(d, "CREATE TABLE Track(id INTEGER PRIMARY KEY AUTOINCREMENT, path TEXT UNIQUE, filename TEXT, "
               "fileBytes INTEGER, rating INTEGER)");
    for(int i = 1; i <= 6; i++){
        snprintf(cmd, sizeof cmd, "INSERT INTO Track(id,path,filename,fileBytes,rating) VALUES(%d,'../MUZYKA/%c.mp3','%c.mp3',100,0)", i, 'a' + i - 1, 'a' + i - 1);
        exec_ok(d, cmd);
    }
    exec_ok(d, full ? "CREATE TABLE Playlist(id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT, parentListId INTEGER, "
                      "isPersisted BOOLEAN, nextListId INTEGER, lastEditTime DATETIME, isExplicitlyExported BOOLEAN)"
                    : "CREATE TABLE Playlist(id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT, parentListId INTEGER, "
                      "isPersisted BOOLEAN, lastEditTime DATETIME, isExplicitlyExported BOOLEAN)");
    exec_ok(d, "CREATE TABLE PlaylistEntity(id INTEGER PRIMARY KEY AUTOINCREMENT, listId INTEGER, trackId INTEGER, "
               "databaseUuid TEXT, nextEntityId INTEGER, membershipReference INTEGER)");
    exec_ok(d, "COMMIT");
    CHECK(sqlite3_close(d) == SQLITE_OK, "close engine");
    CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "open disc");
    exec_ok(d, "CREATE TABLE SONG(ID INTEGER PRIMARY KEY, PATH TEXT, IS_CUE INT, IS_ISO INT)");
    exec_ok(d, "CREATE TABLE PLAYLIST_INFO(ID INTEGER PRIMARY KEY, NAME TEXT, ADD_TIME INT8)");
    for(int i = 0; i < 5; i++){
        snprintf(cmd, sizeof cmd, "INSERT INTO SONG(PATH,IS_CUE,IS_ISO) VALUES('%s/MUZYKA/%c.mp3',0,0)", g_card, 'a' + i);
        exec_ok(d, cmd);
    }
    CHECK(sqlite3_close(d) == SQLITE_OK, "close disc");
    g_cfg.card_root = g_card; g_cfg.disc_db = g_disc; g_cfg.abort_fn = NULL; g_cfg.abort_ctx = NULL; g_cfg.now = 1000;
}

/* "<card>/MUZYKA/<x>.mp3" */
static const char *song(char x){
    static char ring[8][400]; static int k;
    char *b = ring[k++ % 8];
    snprintf(b, 400, "%s/MUZYKA/%c.mp3", g_card, x);
    return b;
}
static int op_is(const epl_plan *p, size_t i, epl_kind kind, const char *name, const char *paths){
    if(i >= p->nops) return 0;
    const epl_op *o = &p->ops[i];
    if(o->kind != kind || !o->name || strcmp(o->name, name)) return 0;
    size_t n = strlen(paths);
    if(o->npaths != n) return 0;
    for(size_t k = 0; k < n; k++) if(strcmp(o->paths[k], song(paths[k]))) return 0;
    return 1;
}
static void touch(const char *path){ FILE *f = fopen(path, "w"); CHECK(f != NULL, "touch"); fclose(f); }

static void c_prepare_first_import(void){
    world("first_import", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'DnB',0,1,3),(2,'Liquid',1,1,0),(3,'Chill',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES"
               "(10,1,1,'U1',11),(11,1,2,'U1',0),(12,2,3,'U1',0);");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK, "ok");
    CHECK(p.nops == 2, "two ops, Chill is empty");
    CHECK(op_is(&p, 0, EPL_CREATE, "DnB", "ab"), "create DnB [a,b]");
    CHECK(op_is(&p, 1, EPL_CREATE, "DnB / Liquid", "c"), "create DnB / Liquid [c]");
    CHECK(p.ops[0].list_id == 1 && p.ops[1].list_id == 2 && !strcmp(p.ops[0].uuid, "U1"), "ids and uuid");
    CHECK(strlen(p.ops[0].hash) == EPL_HASH_LEN, "hash set");
    CHECK(p.stamp[0] != 0, "stamp for the apply");
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_entity_order_follows_chain(void){
    world("entity_order", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'L',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES"
               "(10,1,1,'U1',12),(11,1,2,'U1',10),(12,1,3,'U1',0);");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 1, "one op");
    CHECK(op_is(&p, 0, EPL_CREATE, "L", "bac"), "chain 11,10,12 gives b,a,c");
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_skips_foreign_and_unmatched(void){
    world("foreign", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'Mixed',0,1,2),(2,'OnlyGone',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES"
               "(1,1,1,'U1',2),(2,1,2,'other',3),(3,1,6,'U1',0),"
               "(4,2,3,'other',5),(5,2,6,'U1',0);");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK, "ok");
    CHECK(p.nops == 1 && op_is(&p, 0, EPL_CREATE, "Mixed", "a"), "only the matched own entry; OnlyGone gets no op");
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_broken_chain_orders_by_id(void){
    world("broken_chain", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'L',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES"
               "(30,1,3,'U1',0),(20,1,2,'U1',0);");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 1, "one op");
    CHECK(op_is(&p, 0, EPL_CREATE, "L", "bc"), "two tails: ascending entity id gives b (20), c (30)");
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_unchanged_stamp(void){
    char wal[700];
    world("unchanged", 3, 0, 3, 1);
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 0, "zero ops first");
    epl_plan_free(&p);
    snprintf(wal, sizeof wal, "%s/Engine Library/Database2/m.db-wal", g_card);
    touch(wal);
    CHECK(epl_prepare(&g_cfg, &p) == ED_UNCHANGED, "stamp equal: unchanged, not unsupported");
    CHECK(p.nops == 0, "no ops");
    CASE_DONE();
}

static void c_prepare_wal_refused(void){
    char wal[700];
    world("wal", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'L',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES(1,1,1,'U1',0);");
    snprintf(wal, sizeof wal, "%s/Engine Library/Database2/m.db-wal", g_card);
    touch(wal);
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_UNSUPPORTED, "wal refused");
    CHECK(p.nops == 0 && p.ops == NULL, "no plan");
    CASE_DONE();
}

static void c_prepare_unknown_schema(void){
    world("schema", 3, 1, 0, 1);
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_UNSUPPORTED, "3.1.0 refused");
    CHECK(p.nops == 0, "no plan");
    CASE_DONE();
}

static void c_prepare_missing_playlist_column(void){
    world("nocol", 3, 0, 3, 0);
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_UNSUPPORTED, "Playlist without nextListId refused");
    CHECK(p.nops == 0, "no plan");
    CASE_DONE();
}

static void c_prepare_no_library(void){
    world("nolib", 3, 0, 3, 1);
    char p1[600]; engine_path(p1, sizeof p1, "m.db"); CHECK(unlink(p1) == 0, "remove m.db");
    sqlite3 *d; CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "open disc");
    exec_ok(d, ED_DISC_DDL); exec_ok(d, EPL_DISC_DDL);
    CHECK(epl_identity_put(d, "U1", 1, 5, "DnB", "h") == 1, "identity");
    sqlite3_close(d);
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_NO_LIBRARY, "no library");
    CHECK(p.nops == 0, "no plan");
    CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "reopen disc");
    epl_ident *v = NULL; size_t n = 0;
    CHECK(epl_identity_load(d, &v, &n) == 1 && n == 1 && v[0].pid == 5 && !strcmp(v[0].name, "DnB") && !strcmp(v[0].hash, "h"), "identity unchanged");
    epl_idents_free(v, n);
    sqlite3_close(d);
    CASE_DONE();
}

static unsigned char *slurp(const char *path, long *n){
    FILE *f = fopen(path, "rb"); CHECK(f != NULL, "open for read");
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)*n + 1); CHECK(b != NULL, "malloc");
    CHECK(fread(b, 1, (size_t)*n, f) == (size_t)*n, "read"); fclose(f);
    return b;
}

static void c_prepare_engine_untouched(void){
    world("untouched", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'L',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES(1,1,1,'U1',0);");
    char mp[600], jp[700], wp[700], sp[700];
    engine_path(mp, sizeof mp, "m.db");
    snprintf(jp, sizeof jp, "%s-journal", mp); snprintf(wp, sizeof wp, "%s-wal", mp); snprintf(sp, sizeof sp, "%s-shm", mp);
    long n0, n1;
    unsigned char *b0 = slurp(mp, &n0);
    struct stat s0, s1;
    CHECK(stat(mp, &s0) == 0, "stat before");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 1, "prepare returns an op");
    unsigned char *b1 = slurp(mp, &n1);
    CHECK(stat(mp, &s1) == 0, "stat after");
    CHECK(n0 == n1 && memcmp(b0, b1, (size_t)n0) == 0, "m.db byte-identical");
    CHECK(s0.st_mtim.tv_sec == s1.st_mtim.tv_sec && s0.st_mtim.tv_nsec == s1.st_mtim.tv_nsec, "mtime unchanged");
    CHECK(access(jp, F_OK) != 0 && access(wp, F_OK) != 0 && access(sp, F_OK) != 0, "no journal, wal or shm left");
    free(b0); free(b1);
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_zero_ops_writes_stamp(void){
    world("zero_ops", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'DnB',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES(10,1,1,'U1',11),(11,1,2,'U1',0);");
    const char *paths[] = { song('a'), song('b') };
    char hash[EPL_HASH_LEN + 1];
    epl_hash_paths(paths, 2, hash);
    sqlite3 *d; CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "open disc");
    exec_ok(d, ED_DISC_DDL); exec_ok(d, EPL_DISC_DDL);
    exec_ok(d, "INSERT INTO PLAYLIST_INFO(ID,NAME,ADD_TIME) VALUES(5,'DnB',1)");
    CHECK(epl_identity_put(d, "U1", 1, 5, "DnB", hash) == 1, "identity");
    sqlite3_close(d);
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 0, "matching identities: no ops");
    epl_plan_free(&p);
    CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "reopen disc");
    char st[EPL_STAMP_MAX];
    CHECK(epl_stamp_get(d, st, sizeof st) == 1 && strchr(st, '|'), "stamp written");
    sqlite3_close(d);
    CHECK(epl_prepare(&g_cfg, &p) == ED_UNCHANGED, "next call unchanged");
    CASE_DONE();
}

static void c_prepare_disc_name_clash(void){
    world("clash", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'DnB',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES(1,1,1,'U1',0);");
    disc_sql("INSERT INTO PLAYLIST_INFO(ID,NAME,ADD_TIME) VALUES(3,'dnb',1)");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 1, "one op");
    CHECK(op_is(&p, 0, EPL_CREATE, "DnB (Engine)", "a"), "Engine list gets (Engine)");
    for(size_t i = 0; i < p.nops; i++) CHECK(p.ops[i].pid != 3, "Kamil's playlist untouched");
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_id0_row_ignored(void){
    world("id0", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(0,'Z',0,1,1),(1,'A',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES(10,1,1,'U1',0);");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK, "ok");
    CHECK(p.nops == 1 && op_is(&p, 0, EPL_CREATE, "A", "a") && p.ops[0].list_id == 1, "exactly one CREATE, for list 1");
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_chain_before_filter(void){
    world("chain_filter", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'L',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES"
               "(10,1,2,'U1',11),(11,1,3,'other',12),(12,1,1,'U1',0);");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 1, "one op");
    CHECK(op_is(&p, 0, EPL_CREATE, "L", "ba"), "chain b -> foreign -> a keeps b, a (the whole chain is ordered first)");
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_sibling_order_by_next(void){
    world("sibling_order", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(2,'B',0,1,1),(1,'A',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES(10,1,1,'U1',0),(11,2,2,'U1',0);");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 2, "two ops");
    CHECK(op_is(&p, 0, EPL_CREATE, "B", "b") && op_is(&p, 1, EPL_CREATE, "A", "a"), "B (id 2, next 1) comes before A");
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_no_stamp_with_ops(void){
    world("no_stamp", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'L',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES(10,1,1,'U1',0);");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 1, "one op");
    sqlite3 *d; CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "open disc");
    char st[EPL_STAMP_MAX];
    CHECK(epl_stamp_get(d, st, sizeof st) == 0, "no stamp stored while the plan has ops");
    sqlite3_close(d);
    epl_plan_free(&p);
    CASE_DONE();
}

static void c_prepare_dedups_paths(void){
    world("dedup", 3, 0, 3, 1);
    engine_sql("INSERT INTO Playlist(id,title,parentListId,isPersisted,nextListId) VALUES(1,'L',0,1,0);"
               "INSERT INTO PlaylistEntity(id,listId,trackId,databaseUuid,nextEntityId) VALUES"
               "(10,1,1,'U1',11),(11,1,2,'U1',12),(12,1,1,'U1',13),(13,1,3,'U1',14),(14,1,2,'U1',0);");
    epl_plan p; memset(&p, 0, sizeof p);
    CHECK(epl_prepare(&g_cfg, &p) == ED_OK && p.nops == 1, "one op");
    CHECK(op_is(&p, 0, EPL_CREATE, "L", "abc"), "each path once, first occurrence kept");
    epl_plan_free(&p);
    CASE_DONE();
}

static long long scalar_on(const char *path, const char *sql){
    sqlite3 *d = NULL;
    sqlite3_stmt *st = NULL;
    CHECK(sqlite3_open_v2(path, &d, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK, "scalar open");
    CHECK(sqlite3_prepare_v2(d, sql, -1, &st, NULL) == SQLITE_OK, "scalar prepare");
    CHECK(sqlite3_step(st) == SQLITE_ROW, "scalar row");
    long long value = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    CHECK(sqlite3_close(d) == SQLITE_OK, "scalar close");
    return value;
}

static void owned_disc(const char *name, const char *members){
    char sql[1800];
    snprintf(sql, sizeof sql,
        "%s%s"
        "CREATE TABLE CUSTOM_PLAYLIST(ID INTEGER PRIMARY KEY AUTOINCREMENT,PLAYLIST_ID INTEGER,PATH TEXT);"
        "INSERT INTO PLAYLIST_INFO(ID,NAME,ADD_TIME) VALUES(10,'%s',1);"
        "INSERT INTO DISKOS_ENGINE_PLAYLIST_OWNED(PID,DELETED) VALUES(10,0);",
        ED_DISC_DDL, EPL_DISC_DDL, name);
    disc_sql(sql);
    for(const char *p=members;*p;p++){
        snprintf(sql, sizeof sql, "INSERT INTO CUSTOM_PLAYLIST(PLAYLIST_ID,PATH) VALUES(10,'%s');", song(*p));
        disc_sql(sql);
    }
}

static void c_owned_create_update_delete(void){
    char mp[600], bp[700], sql[1400];
    world("owned_cycle", 3, 0, 3, 1);
    owned_disc("My; Set", "ba");
    CHECK(epl_owned_sync(&g_cfg) == ED_OK, "first push");
    engine_path(mp, sizeof mp, "m.db");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM Playlist WHERE title='My- Set' AND parentListId=0;") == 1,
          "safe Engine root title created");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM PlaylistEntity;") == 2, "two Engine members");
    CHECK(scalar_on(mp, "SELECT trackId FROM PlaylistEntity WHERE id=(SELECT MIN(id) FROM PlaylistEntity);") == 2,
          "first member is b");
    CHECK(scalar_on(g_disc, "SELECT ENGINE_LIST_ID FROM DISKOS_ENGINE_PLAYLISTS WHERE PID=10;") == 1,
          "durable identity allocated");
    CHECK(scalar_on(g_disc, "SELECT LENGTH(HASH) FROM DISKOS_ENGINE_PLAYLISTS WHERE PID=10;") == EPL_HASH_LEN,
          "completed hash stored");
    snprintf(bp, sizeof bp, "%s/Engine Library/Database2/diskOS/m.db.U1.bak", g_card);
    CHECK(access(bp, F_OK) == 0, "one-time backup exists");
    CHECK(epl_owned_sync(&g_cfg) == ED_UNCHANGED, "matching mirror is unchanged");

    snprintf(sql, sizeof sql,
        "UPDATE PLAYLIST_INFO SET NAME='Renamed' WHERE ID=10;"
        "DELETE FROM CUSTOM_PLAYLIST WHERE PLAYLIST_ID=10;"
        "INSERT INTO CUSTOM_PLAYLIST(PLAYLIST_ID,PATH) VALUES(10,'%s');", song('c'));
    disc_sql(sql);
    CHECK(epl_owned_sync(&g_cfg) == ED_OK, "rename and replace push");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM Playlist WHERE id=1 AND title='Renamed';") == 1,
          "same Engine playlist renamed");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM PlaylistEntity WHERE listId=1 AND trackId=3;") == 1,
          "membership replaced");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM PlaylistEntity WHERE listId=1;") == 1, "old members removed");

    disc_sql("DELETE FROM CUSTOM_PLAYLIST WHERE PLAYLIST_ID=10;DELETE FROM PLAYLIST_INFO WHERE ID=10;"
             "UPDATE DISKOS_ENGINE_PLAYLIST_OWNED SET DELETED=1 WHERE PID=10;");
    CHECK(epl_owned_sync(&g_cfg) == ED_OK, "delete push");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM Playlist WHERE id=1;") == 0, "Engine playlist deleted");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM PlaylistEntity WHERE listId=1;") == 0, "Engine members deleted");
    CHECK(scalar_on(g_disc, "SELECT COUNT(*) FROM DISKOS_ENGINE_PLAYLIST_OWNED WHERE PID=10;") == 0,
          "outbox tombstone completed");
    CHECK(scalar_on(g_disc, "SELECT COUNT(*) FROM DISKOS_ENGINE_PLAYLISTS WHERE PID=10;") == 0,
          "identity completed");
    CASE_DONE();
}

static void c_owned_unmatched_retries(void){
    char mp[600], sql[1200];
    world("owned_unmatched", 3, 0, 3, 1);
    owned_disc("Partial", "a");
    snprintf(sql, sizeof sql, "INSERT INTO CUSTOM_PLAYLIST(PLAYLIST_ID,PATH) VALUES(10,'%s/MUZYKA/z.mp3');", g_card);
    disc_sql(sql);
    CHECK(epl_owned_sync(&g_cfg) == ED_OK, "known subset pushed");
    engine_path(mp, sizeof mp, "m.db");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM PlaylistEntity WHERE trackId=1;") == 1, "known track present");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM PlaylistEntity;") == 1, "unknown track omitted");
    CHECK(scalar_on(g_disc, "SELECT LENGTH(HASH) FROM DISKOS_ENGINE_PLAYLISTS WHERE PID=10;") == 0,
          "incomplete mirror remains pending");
    CHECK(epl_owned_sync(&g_cfg) == ED_UNCHANGED, "pending item is rechecked without rewriting equal subset");
    CHECK(scalar_on(g_disc, "SELECT LENGTH(HASH) FROM DISKOS_ENGINE_PLAYLISTS WHERE PID=10;") == 0,
          "pending marker retained");
    CASE_DONE();
}

static void c_owned_retry_id_is_reserved(void){
    world("owned_reserved", 3, 0, 3, 1);
    disc_sql(ED_DISC_DDL);
    disc_sql(EPL_DISC_DDL);
    disc_sql("CREATE TABLE CUSTOM_PLAYLIST(ID INTEGER PRIMARY KEY AUTOINCREMENT,PLAYLIST_ID INTEGER,PATH TEXT);"
             "INSERT INTO PLAYLIST_INFO(ID,NAME,ADD_TIME) VALUES(10,'Pending',1),(11,'New',2);"
             "INSERT INTO DISKOS_ENGINE_PLAYLIST_OWNED(PID,DELETED) VALUES(10,0),(11,0);"
             "INSERT INTO DISKOS_ENGINE_PLAYLISTS(ENGINE_UUID,ENGINE_LIST_ID,PID,NAME,HASH) "
             "VALUES('U1',5,10,'Pending','');");
    CHECK(epl_owned_sync(&g_cfg) == ED_OK, "retry and new owner pushed");
    CHECK(scalar_on(g_disc, "SELECT ENGINE_LIST_ID FROM DISKOS_ENGINE_PLAYLISTS WHERE PID=10;") == 5,
          "pending id retained");
    CHECK(scalar_on(g_disc, "SELECT ENGINE_LIST_ID FROM DISKOS_ENGINE_PLAYLISTS WHERE PID=11;") == 6,
          "new id allocated above pending reservation");
    char mp[600]; engine_path(mp, sizeof mp, "m.db");
    CHECK(scalar_on(mp, "SELECT COUNT(*) FROM Playlist WHERE id IN(5,6);") == 2, "both Engine rows exist");
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"chain_in_order",           c_chain_in_order},
        {"chain_broken_fallback",    c_chain_broken_fallback},
        {"chain_large",              c_chain_large},
        {"utf8_cut",                 c_utf8_cut},
        {"join_path",                c_join_path},
        {"names_dup_by_engine_id",   c_names_dup_by_engine_id},
        {"names_disc_clash_folded",  c_names_disc_clash_folded},
        {"names_cut_159",            c_names_cut_159},
        {"names_cut_then_dup",       c_names_cut_then_dup},
        {"hash_paths",               c_hash_paths},
        {"ddl_idempotent", c_ddl_idempotent},
        {"identity_roundtrip", c_identity_roundtrip},
        {"identity_pid_unique", c_identity_pid_unique},
        {"stamp_roundtrip", c_stamp_roundtrip},
        {"decide_first_import", c_decide_first_import},
        {"decide_keep", c_decide_keep},
        {"decide_replace", c_decide_replace},
        {"decide_rename_only", c_decide_rename_only},
        {"decide_delete_gone", c_decide_delete_gone},
        {"decide_uuid_change", c_decide_uuid_change},
        {"decide_missing_pid", c_decide_missing_pid},
        {"decide_never_foreign_pid", c_decide_never_foreign_pid},
        {"decide_skips_owned", c_decide_skips_owned},
        {"gate_cases", c_gate_cases},
        {"prepare_first_import", c_prepare_first_import},
        {"prepare_entity_order_follows_chain", c_prepare_entity_order_follows_chain},
        {"prepare_skips_foreign_and_unmatched", c_prepare_skips_foreign_and_unmatched},
        {"prepare_broken_chain_orders_by_id", c_prepare_broken_chain_orders_by_id},
        {"prepare_unchanged_stamp", c_prepare_unchanged_stamp},
        {"prepare_wal_refused", c_prepare_wal_refused},
        {"prepare_unknown_schema", c_prepare_unknown_schema},
        {"prepare_missing_playlist_column", c_prepare_missing_playlist_column},
        {"prepare_no_library", c_prepare_no_library},
        {"prepare_engine_untouched", c_prepare_engine_untouched},
        {"prepare_zero_ops_writes_stamp", c_prepare_zero_ops_writes_stamp},
        {"prepare_disc_name_clash", c_prepare_disc_name_clash},
        {"prepare_id0_row_ignored", c_prepare_id0_row_ignored},
        {"prepare_chain_before_filter", c_prepare_chain_before_filter},
        {"prepare_sibling_order_by_next", c_prepare_sibling_order_by_next},
        {"prepare_no_stamp_with_ops", c_prepare_no_stamp_with_ops},
        {"prepare_dedups_paths", c_prepare_dedups_paths},
        {"owned_create_update_delete", c_owned_create_update_delete},
        {"owned_unmatched_retries", c_owned_unmatched_retries},
        {"owned_retry_id_is_reserved", c_owned_retry_id_is_reserved},
    };
    int pass = 0, total = sizeof cases / sizeof cases[0];
    for(int i = 0; i < total; i++){
        fflush(NULL);
        pid_t pid = fork();
        if(pid < 0){ perror("fork"); return 2; }
        if(pid == 0){ cases[i].fn(); _exit(g_case_done ? CASE_OK : 3); }
        int st = 0;
        if(waitpid(pid, &st, 0) != pid){ perror("waitpid"); return 2; }
        int ok = WIFEXITED(st) && WEXITSTATUS(st) == CASE_OK;
        printf("[%s] %s\n", ok ? "PASS" : "FAIL", cases[i].name);
        pass += ok;
    }
    printf("\n%d/%d passed\n", pass, total);
    return pass == total ? 0 : 1;
}
