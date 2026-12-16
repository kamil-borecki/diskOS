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
