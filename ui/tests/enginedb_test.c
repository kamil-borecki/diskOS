/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Off-device host test for enginedb.c (pure logic: folding, paths, schema gate, merge rule).
 * Each case runs in a fork()ed child, same harness style as config_test.c. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <dirent.h>
#include "enginedb.h"
#include "sqlite3.h"

#define CHECK(cond, msg) do{ if(!(cond)){ fprintf(stderr, "    assert failed: %s (%s:%d)\n", msg, __FILE__, __LINE__); _exit(1); } }while(0)

#define CASE_OK 42
static int g_case_done;
#define CASE_DONE() (g_case_done = 1)

static void c_fold_basic(void){
    CHECK(ed_fold_cmp("/tmp/sdcard/MUZYKA/a.mp3", "/tmp/sdcard/muzyka/A.MP3") == 0, "ascii fold");
    CHECK(ed_fold_cmp("ŁĄKA/Źdźbło.flac", "łąka/źdźbło.FLAC") == 0, "polish fold");
    CHECK(ed_fold_cmp("ÀÉÎÕÜ", "àéîõü") == 0, "latin-1 fold");
    CHECK(ed_fold_cmp("×", "÷") != 0, "U+00D7 not folded");
    CHECK(ed_fold_cmp("ЖУК", "жук") != 0, "cyrillic not folded");
    CHECK(ed_fold_cmp("a", "b") < 0 && ed_fold_cmp("b", "a") > 0, "ordering");
    CHECK(ed_fold_cmp("abc", "abc") == 0 && ed_fold_cmp("ab", "abc") < 0 && ed_fold_cmp("abc", "ab") > 0, "prefix");
    CASE_DONE();
}

static void c_fold_latin_ext_a(void){
    /* Every code point in U+0100..U+017F against CaseFolding.txt simple (C/S) mappings. */
    for(unsigned c = 0x100; c <= 0x17F; c++){
        unsigned want = c;                              /* default: folds to itself */
        if(c <= 0x12F) want = (c & 1) ? c : c + 1;
        else if(c == 0x130 || c == 0x131) want = c;     /* no simple fold */
        else if(c <= 0x137) want = (c & 1) ? c : c + 1;
        else if(c == 0x138) want = c;
        else if(c <= 0x148) want = (c & 1) ? c + 1 : c; /* 0139..0148 odd->even */
        else if(c == 0x149) want = c;                   /* only an F mapping */
        else if(c <= 0x177) want = (c & 1) ? c : c + 1;
        else if(c == 0x178) want = 0xFF;
        else if(c <= 0x17E) want = (c & 1) ? c + 1 : c; /* 0179..017E odd->even */
        else want = 0x73;                               /* 017F -> s */
        char a[8], b[8];
        a[0] = (char)(0xC0 | (c >> 6)); a[1] = (char)(0x80 | (c & 0x3F)); a[2] = 0;
        if(want < 0x80){ b[0] = (char)want; b[1] = 0; }
        else { b[0] = (char)(0xC0 | (want >> 6)); b[1] = (char)(0x80 | (want & 0x3F)); b[2] = 0; }
        if(ed_fold_cmp(a, b) != 0){
            fprintf(stderr, "    U+%04X should fold to U+%04X\n", c, want);
            CHECK(0, "latin ext-a fold");
        }
    }
    /* named irregulars */
    CHECK(ed_fold_cmp("İ", "i") != 0 && ed_fold_cmp("İ", "ı") != 0, "U+0130 unfolded");
    CHECK(ed_fold_cmp("ı", "i") != 0, "U+0131 unfolded");
    CHECK(ed_fold_cmp("ĸ", "K") != 0, "U+0138 unfolded");
    CHECK(ed_fold_cmp("ŉ", "ʼn") != 0, "U+0149 unfolded");
    CHECK(ed_fold_cmp("Ÿ", "ÿ") == 0, "U+0178 -> U+00FF");
    CHECK(ed_fold_cmp("ſ", "s") == 0 && ed_fold_cmp("ſ", "S") == 0, "U+017F -> s");
    CHECK(ed_fold_cmp("Ĺ", "ĺ") == 0 && ed_fold_cmp("Ň", "ň") == 0, "0139..0148");
    CHECK(ed_fold_cmp("Ź", "ź") == 0 && ed_fold_cmp("Ž", "ž") == 0, "0179..017E");
    CASE_DONE();
}

static void c_fold_invalid(void){
    CHECK(ed_fold_cmp("\xC3", "\xC3\x83") != 0, "truncated lead byte is not U+00C3");
    CHECK(ed_fold_cmp("\xC3(", "\xC3(") == 0, "identical invalid equal");
    CHECK(ed_fold_cmp("\xC0\x81", "A") != 0, "overlong not folded");
    CHECK(ed_fold_cmp("\xFF", "\xFE") > 0, "bytes compare");
    CASE_DONE();
}

static void c_resolve(void){
    char o[ED_PATH_MAX];
    CHECK(ed_resolve_path("../MUZYKA/x y/a.mp3", "/tmp/sdcard", o, sizeof o) == 0 && !strcmp(o, "/tmp/sdcard/MUZYKA/x y/a.mp3"), "resolve");
    CHECK(ed_resolve_path(NULL, "/tmp/sdcard", o, sizeof o) == -1, "null (Beatport row)");
    CHECK(ed_resolve_path("", "/tmp/sdcard", o, sizeof o) == -1, "empty");
    CHECK(ed_resolve_path("/abs/a.mp3", "/tmp/sdcard", o, sizeof o) == -1, "absolute");
    CHECK(ed_resolve_path("MUZYKA/a.mp3", "/tmp/sdcard", o, sizeof o) == -1, "no ../");
    CHECK(ed_resolve_path("../../a.mp3", "/tmp/sdcard", o, sizeof o) == -1, "escapes card");
    CHECK(ed_resolve_path("../A/../b.mp3", "/tmp/sdcard", o, sizeof o) == -1, "inner ..");
    CHECK(ed_resolve_path("../A//b.mp3", "/tmp/sdcard", o, sizeof o) == -1, "double slash");
    CHECK(ed_resolve_path("../A/./b.mp3", "/tmp/sdcard", o, sizeof o) == -1, "dot segment");
    CHECK(ed_resolve_path("../a.mp3", "/tmp/sdcard", o, 8) == -1, "too long");
    /* exact fit: "/tmp/sdcard/a.mp3" is 17 chars, needs cap 18 */
    CHECK(ed_resolve_path("../a.mp3", "/tmp/sdcard", o, 18) == 0, "exact fit");
    CHECK(ed_resolve_path("../a.mp3", "/tmp/sdcard", o, 17) == -1, "no room for NUL");
    CHECK(ed_resolve_path("../a.mp3", NULL, o, sizeof o) == -1, "null root");
    CHECK(ed_resolve_path("../a.mp3", "/tmp/sdcard", NULL, 64) == -1, "null out");
    CASE_DONE();
}

static void c_schema_and_stars(void){
    CHECK(ed_schema_supported(3,0,3) && ed_schema_supported(3,0,0), "known");
    CHECK(ed_schema_supported(3,0,1) && ed_schema_supported(3,0,2), "known mid");
    CHECK(!ed_schema_supported(3,0,4) && !ed_schema_supported(3,1,0) && !ed_schema_supported(2,20,3), "unknown refused");
    CHECK(!ed_schema_supported(4,0,0) && !ed_schema_supported(3,0,-1), "more unknown");
    CHECK(ed_stars_from_engine(0)==0 && ed_stars_from_engine(20)==1 && ed_stars_from_engine(100)==5 && ed_stars_from_engine(250)==5 && ed_stars_from_engine(-5)==0, "stars");
    CHECK(ed_stars_from_engine(40)==2 && ed_stars_from_engine(60)==3 && ed_stars_from_engine(80)==4, "stars mid");
    CHECK(ed_engine_from_stars(3)==60 && ed_engine_from_stars(0)==0 && ed_engine_from_stars(5)==100, "engine value");
    CHECK(ed_engine_from_stars(9)==100 && ed_engine_from_stars(-1)==0, "engine clamp");
    CASE_DONE();
}

static void c_merge(void){
    CHECK(ed_merge(0, 4, 2, 5) == ED_TAKE_ENGINE, "not pending");
    CHECK(ed_merge(1, -1, 3, 0) == ED_WRITE_DISC, "new, engine unrated");
    CHECK(ed_merge(1, -1, 3, 4) == ED_TAKE_ENGINE, "new, rated on Mixstream");
    CHECK(ed_merge(1, 5, 2, 5) == ED_WRITE_DISC, "engine unchanged");
    CHECK(ed_merge(1, 5, 2, 3) == ED_TAKE_ENGINE, "engine changed since");
    CHECK(ed_merge(1, 5, 0, 5) == ED_WRITE_DISC, "clear");
    CASE_DONE();
}

/* ---- Disc-side ratings table ---- */
static sqlite3 *disc_open(void){
    sqlite3 *d = NULL;
    if(sqlite3_open(":memory:", &d) != SQLITE_OK) return NULL;
    if(sqlite3_exec(d, ED_DISC_DDL, 0, 0, 0) != SQLITE_OK){ sqlite3_close(d); return NULL; }
    return d;
}
static int disc_int(sqlite3 *d, const char *sql, int null_val){
    sqlite3_stmt *st; int v = -999;
    if(sqlite3_prepare_v2(d, sql, -1, &st, NULL) != SQLITE_OK) return v;
    if(sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_type(st, 0) == SQLITE_NULL ? null_val : sqlite3_column_int(st, 0);
    sqlite3_finalize(st); return v;
}

static void c_disc_set_get_roundtrip(void){
    sqlite3 *d = disc_open(); CHECK(d, "open");
    CHECK(ed_rating_set(d, "/tmp/sdcard/a.mp3", 4, 1000) == 1, "set");
    CHECK(ed_rating_get(d, "/tmp/sdcard/a.mp3") == 4, "get");
    CHECK(disc_int(d, "SELECT PENDING FROM DISKOS_RATINGS", -1) == 1, "pending");
    CHECK(disc_int(d, "SELECT BASE FROM DISKOS_RATINGS", -1) == -1, "base null");
    CHECK(disc_int(d, "SELECT UPDATED_AT FROM DISKOS_RATINGS", -1) == 1000, "updated_at");
    sqlite3_close(d); CASE_DONE();
}
static void c_disc_set_keeps_base(void){
    sqlite3 *d = disc_open(); CHECK(d, "open");
    CHECK(sqlite3_exec(d, "INSERT INTO DISKOS_RATINGS(PATH,STARS,BASE,PENDING,UPDATED_AT) VALUES('p',3,5,0,1)", 0,0,0) == SQLITE_OK, "seed");
    CHECK(ed_rating_set(d, "p", 2, 50) == 1, "set");
    CHECK(disc_int(d, "SELECT BASE FROM DISKOS_RATINGS", -1) == 5, "base kept");
    CHECK(disc_int(d, "SELECT STARS FROM DISKOS_RATINGS", -1) == 2, "stars");
    CHECK(disc_int(d, "SELECT PENDING FROM DISKOS_RATINGS", -1) == 1, "pending");
    CHECK(disc_int(d, "SELECT UPDATED_AT FROM DISKOS_RATINGS", -1) == 50, "updated_at");
    sqlite3_close(d); CASE_DONE();
}
static void c_disc_set_rejects_out_of_range(void){
    sqlite3 *d = disc_open(); CHECK(d, "open");
    CHECK(ed_rating_set(d, "p", 6, 1) == 0, "6 rejected");
    CHECK(ed_rating_set(d, "p", -1, 1) == 0, "-1 rejected");
    CHECK(ed_rating_set(d, NULL, 3, 1) == 0, "NULL path rejected");
    CHECK(ed_rating_set(NULL, "p", 3, 1) == 0, "NULL db rejected");
    CHECK(disc_int(d, "SELECT COUNT(*) FROM DISKOS_RATINGS", -1) == 0, "no row written");
    sqlite3_close(d); CASE_DONE();
}
static void c_disc_get_missing_is_0(void){
    sqlite3 *d = disc_open(); CHECK(d, "open");
    CHECK(ed_rating_get(d, "nope") == 0, "missing is 0");
    CHECK(ed_rating_get(NULL, "nope") == -1, "NULL db is -1");
    sqlite3_close(d); CASE_DONE();
}
static void c_disc_get_error_is_minus1(void){
    sqlite3 *d = NULL; CHECK(sqlite3_open(":memory:", &d) == SQLITE_OK, "open");
    CHECK(ed_rating_get(d, "p") == -1, "no table is -1");
    CHECK(ed_rating_set(d, "p", 1, 1) == 0, "no table set is 0");
    sqlite3_close(d); CASE_DONE();
}
static void c_disc_ddl_idempotent(void){
    sqlite3 *d = disc_open(); CHECK(d, "open");
    CHECK(sqlite3_exec(d, ED_DISC_DDL, 0, 0, 0) == SQLITE_OK, "second run");
    CHECK(sqlite3_exec(d, "INSERT INTO DISKOS_ENGINE_META(K,V) VALUES('engine_uuid','x')", 0,0,0) == SQLITE_OK, "meta table usable");
    sqlite3_close(d); CASE_DONE();
}

/* ---- backup ---- */
#define CARD_BASE "/tmp/diskos_edtest"
static char g_card[256];
static void card_new(const char *name){
    char cmd[600];
    snprintf(g_card, sizeof g_card, CARD_BASE "/%s", name);
    snprintf(cmd, sizeof cmd, "rm -rf '%s' && mkdir -p '%s/Engine Library/Database2'", g_card, g_card);
    CHECK(system(cmd) == 0, "card dir");
}
static void mkp(char *out, size_t cap, const char *tail){ snprintf(out, cap, "%s/Engine Library/Database2%s%s", g_card, tail[0] ? "/" : "", tail); }
static unsigned char *write_db(size_t n){
    char p[600]; mkp(p, sizeof p, "m.db");
    unsigned char *buf = malloc(n); CHECK(buf, "malloc");
    srand(1234); for(size_t i = 0; i < n; i++) buf[i] = (unsigned char)rand();
    FILE *f = fopen(p, "wb"); CHECK(f, "create m.db");
    CHECK(fwrite(buf, 1, n, f) == n, "write m.db"); fclose(f);
    return buf;
}
static int file_eq(const char *path, const unsigned char *want, size_t n){
    FILE *f = fopen(path, "rb"); if(!f) return 0;
    unsigned char *got = malloc(n + 1); size_t r = fread(got, 1, n + 1, f); fclose(f);
    int ok = r == n && memcmp(got, want, n) == 0; free(got); return ok;
}
static int exists(const char *p){ struct stat s; return stat(p, &s) == 0; }
static int dir_entries(const char *p){
    DIR *d = opendir(p); if(!d) return -1;
    int n = 0; struct dirent *e; while((e = readdir(d))) if(strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
    closedir(d); return n;
}

static void c_backup_copies_exact_bytes(void){
    card_new("copies"); size_t n = 3u << 20; unsigned char *b = write_db(n);
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_OK, "ok");
    char bak[600], part[600]; mkp(bak, sizeof bak, "diskOS/m.db.u1.bak"); mkp(part, sizeof part, "diskOS/m.db.u1.bak.part");
    CHECK(file_eq(bak, b, n), "bak identical");
    CHECK(!exists(part), "no part");
    char db[600]; mkp(db, sizeof db, "m.db"); CHECK(file_eq(db, b, n), "m.db untouched");
    free(b); CASE_DONE();
}
static void c_backup_exists_is_noop(void){
    card_new("noop"); size_t n = 1u << 20; unsigned char *b = write_db(n);
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_OK, "first");
    char bak[600]; mkp(bak, sizeof bak, "diskOS/m.db.u1.bak");
    struct timespec old[2] = {{1000000, 0}, {1000000, 0}};
    CHECK(utimensat(AT_FDCWD, bak, old, 0) == 0, "backdate");
    /* even with no space and a vanished m.db, an existing backup is a no-op */
    ed_test_free_bytes = 0;
    char db[600]; mkp(db, sizeof db, "m.db"); unlink(db);
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_OK, "second");
    struct stat s; CHECK(stat(bak, &s) == 0 && s.st_mtime == 1000000, "mtime unchanged");
    free(b); CASE_DONE();
}
static void c_backup_no_space(void){
    card_new("nospace"); size_t n = 1u << 20; unsigned char *b = write_db(n);
    ed_test_free_bytes = (int64_t)n; /* short of the 16 MiB margin */
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_NO_SPACE, "no space");
    char dir[600]; mkp(dir, sizeof dir, "diskOS");
    CHECK(!exists(dir) || dir_entries(dir) == 0, "no diskOS files");
    ed_test_free_bytes = (int64_t)n + (16 << 20); /* exactly enough */
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_OK, "exact fit ok");
    free(b); CASE_DONE();
}
static int abort_always(void *ctx){ (void)ctx; return 1; }
static int abort_counter(void *ctx){ (*(int *)ctx)++; return 0; }
static void c_backup_abort_removes_part(void){
    card_new("abort"); size_t n = 3u << 20; unsigned char *b = write_db(n);
    ed_test_abort_after_chunks = 1;
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_ABORTED, "aborted");
    char bak[600], part[600], db[600], dir[600];
    mkp(bak, sizeof bak, "diskOS/m.db.u1.bak"); mkp(part, sizeof part, "diskOS/m.db.u1.bak.part");
    mkp(db, sizeof db, "m.db"); mkp(dir, sizeof dir, "diskOS");
    CHECK(!exists(part) && !exists(bak), "no part, no bak");
    CHECK(dir_entries(dir) == 0, "folder empty");
    CHECK(file_eq(db, b, n), "m.db unchanged");
    ed_test_abort_after_chunks = -1;
    CHECK(ed_backup_ensure(g_card, "u1", abort_always, NULL) == ED_ABORTED, "caller abort_fn honoured");
    CHECK(!exists(part) && !exists(bak), "still clean");
    int calls = 0;
    CHECK(ed_backup_ensure(g_card, "u1", abort_counter, &calls) == ED_OK && calls >= 3, "abort_fn checked before each of 3 chunks");
    free(b); CASE_DONE();
}
static void c_backup_missing_db(void){
    card_new("missing");
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_NO_LIBRARY, "no library");
    char dir[600]; mkp(dir, sizeof dir, "diskOS");
    CHECK(!exists(dir), "no folder created");
    CASE_DONE();
}

int main(void){
    struct { const char *name; void (*fn)(void); } cases[] = {
        {"fold_basic",         c_fold_basic},
        {"fold_latin_ext_a",   c_fold_latin_ext_a},
        {"fold_invalid_utf8",  c_fold_invalid},
        {"resolve_path",       c_resolve},
        {"schema_and_stars",   c_schema_and_stars},
        {"merge_rule",         c_merge},
        {"disc_set_get_roundtrip", c_disc_set_get_roundtrip},
        {"disc_set_keeps_base",    c_disc_set_keeps_base},
        {"disc_set_rejects_6",     c_disc_set_rejects_out_of_range},
        {"disc_get_missing_is_0",  c_disc_get_missing_is_0},
        {"disc_get_error_is_minus1", c_disc_get_error_is_minus1},
        {"disc_ddl_idempotent",    c_disc_ddl_idempotent},
        {"backup_copies_exact_bytes", c_backup_copies_exact_bytes},
        {"backup_exists_is_noop",  c_backup_exists_is_noop},
        {"backup_no_space",        c_backup_no_space},
        {"backup_abort_removes_part", c_backup_abort_removes_part},
        {"backup_missing_db",      c_backup_missing_db},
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
