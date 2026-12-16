/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for engineplaylists.c (pure logic: chain order, names, member hash).
 * Each case runs in a fork()ed child, same harness style as enginedb_test.c. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "engineplaylists.h"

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
    epl_ident i = {uuid, id, pid, name, hash};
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

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"chain_in_order",           c_chain_in_order},
        {"chain_broken_fallback",    c_chain_broken_fallback},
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
        {"gate_cases", c_gate_cases},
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
