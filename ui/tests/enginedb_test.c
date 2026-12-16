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
static void c_backup_dir_is_file(void){
    card_new("dirfile"); size_t n = 1u << 20; unsigned char *b = write_db(n);
    char dir[600], part[600], bak[600], db[600];
    mkp(dir, sizeof dir, "diskOS"); mkp(part, sizeof part, "diskOS/m.db.u1.bak.part");
    mkp(bak, sizeof bak, "diskOS/m.db.u1.bak"); mkp(db, sizeof db, "m.db");
    FILE *f = fopen(dir, "wb"); CHECK(f && fputs("not a folder", f) >= 0, "Database2/diskOS as a file"); fclose(f);
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_BACKUP_FAILED, "backup failed");
    struct stat s; CHECK(stat(dir, &s) == 0 && S_ISREG(s.st_mode) && s.st_size == 12, "the file is left alone");
    CHECK(!exists(part) && !exists(bak), "no part, no bak");
    CHECK(file_eq(db, b, n), "m.db untouched");
    free(b); CASE_DONE();
}
static void c_backup_bad_uuid(void){
    card_new("baduuid"); size_t n = 1u << 20; unsigned char *b = write_db(n);
    CHECK(ed_backup_ensure(g_card, "", NULL, NULL) == ED_ERROR, "empty uuid");
    CHECK(ed_backup_ensure(g_card, "a/b", NULL, NULL) == ED_ERROR, "uuid with a slash");
    CHECK(ed_backup_ensure(g_card, NULL, NULL, NULL) == ED_ERROR, "no uuid");
    CHECK(ed_backup_ensure(NULL, "u1", NULL, NULL) == ED_ERROR, "no card root");
    char dir[600], db[600]; mkp(dir, sizeof dir, "diskOS"); mkp(db, sizeof db, "m.db");
    CHECK(!exists(dir), "nothing created");
    CHECK(file_eq(db, b, n), "m.db untouched");
    free(b); CASE_DONE();
}
static void c_backup_stale_part_removed_first(void){
    /* A .part left by an earlier run (power cut mid-copy) is removed before the free-space check, so it
     * does not count against the space the new copy needs. */
    card_new("stale"); size_t n = 1u << 20; unsigned char *b = write_db(n);
    char part[600], bak[600]; mkp(part, sizeof part, "diskOS/m.db.u1.bak.part"); mkp(bak, sizeof bak, "diskOS/m.db.u1.bak");
    char dir[600]; mkp(dir, sizeof dir, "diskOS"); CHECK(mkdir(dir, 0777) == 0, "mkdir");
    FILE *f = fopen(part, "wb"); CHECK(f && fwrite(b, 1, 4096, f) == 4096, "stale part"); fclose(f);
    ed_test_free_bytes = 0;
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_NO_SPACE, "no space");
    CHECK(!exists(part), "stale part removed before the check");
    ed_test_free_bytes = -1;
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_OK && file_eq(bak, b, n), "then a full copy");
    free(b); CASE_DONE();
}
static void c_backup_datasync_every_16mib(void){
    /* The copy is pushed to the card every 16 MiB and once more at the end, so the page cache it fills can be
     * dropped while music plays; a failed fdatasync fails the backup and removes the .part. */
    card_new("datasync"); size_t n = (16u << 20) + 1; unsigned char *b = write_db(n);
    char part[600], bak[600], db[600];
    mkp(part, sizeof part, "diskOS/m.db.u1.bak.part"); mkp(bak, sizeof bak, "diskOS/m.db.u1.bak"); mkp(db, sizeof db, "m.db");
    ed_test_datasync_calls = 0;
    CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_OK, "ok");
    CHECK(ed_test_datasync_calls == 2, "fdatasync at 16 MiB and for the last byte");
    CHECK(file_eq(bak, b, n), "bak identical");
    for(int at = 1; at <= 2; at++){   /* the 16 MiB sync, then the final one */
        CHECK(unlink(bak) == 0, "drop bak");
        ed_test_datasync_calls = 0; ed_test_datasync_fail_at = at;
        CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_BACKUP_FAILED, "fdatasync failure fails the backup");
        CHECK(ed_test_datasync_calls == at, "stopped at the failure");
        CHECK(!exists(part) && !exists(bak), "no part, no bak");
        CHECK(file_eq(db, b, n), "m.db untouched");
        ed_test_datasync_fail_at = 0;
        CHECK(ed_backup_ensure(g_card, "u1", NULL, NULL) == ED_OK, "retry ok");
    }
    free(b); CASE_DONE();
}

/* ---- sync pass ---- */
typedef struct { const char *path; const char *filename; long long bytes; int rating; } erow_t;  /* path may be NULL */
typedef struct { const char *path; int stars, base, pending; long long upd; } rrow_t;            /* base -1 = NULL */

static char g_disc[300];
static void sync_case(const char *name){
    card_new(name);
    snprintf(g_disc, sizeof g_disc, CARD_BASE "/%s.song.db", name);
    unlink(g_disc);
}
/* "<card>" + tail, from a ring of buffers so several can be live in one initializer */
static const char *cp(const char *tail){
    static char ring[24][600]; static int k;
    char *b = ring[k++ % 24];
    snprintf(b, 600, "%s%s", g_card, tail);
    return b;
}
static void exec_ok(sqlite3 *d, const char *sql){
    char *err = NULL;
    if(sqlite3_exec(d, sql, 0, 0, &err) != SQLITE_OK){
        fprintf(stderr, "    sql failed: %s: %s\n", sql, err ? err : "?");
        sqlite3_free(err); CHECK(0, "exec");
    }
}
static void step_done(sqlite3_stmt *st){ CHECK(sqlite3_step(st) == SQLITE_DONE, "step"); sqlite3_reset(st); }
static void bind_opt_text(sqlite3_stmt *st, int i, const char *s){ if(s) sqlite3_bind_text(st, i, s, -1, SQLITE_TRANSIENT); else sqlite3_bind_null(st, i); }

static void engine_path(char *out, size_t cap, const char *tail){ snprintf(out, cap, "%s/Engine Library/Database2/%s", g_card, tail); }

/* Engine fixture in <card>/Engine Library/Database2/m.db (rollback journal, like Kamil's card). */
static void make_engine_x(int maj, int min, int pat, const char *uuid, const erow_t *rows, int n, int with_rating){
    char p[600]; engine_path(p, sizeof p, "m.db"); unlink(p);
    sqlite3 *d; CHECK(sqlite3_open(p, &d) == SQLITE_OK, "open engine");
    exec_ok(d, "BEGIN");
    exec_ok(d, "CREATE TABLE Information(id INTEGER PRIMARY KEY, uuid TEXT, schemaVersionMajor INTEGER, "
               "schemaVersionMinor INTEGER, schemaVersionPatch INTEGER)");
    if(with_rating){
        exec_ok(d, "CREATE TABLE Track(id INTEGER PRIMARY KEY AUTOINCREMENT, path TEXT UNIQUE, filename TEXT, "
                   "fileBytes INTEGER, rating INTEGER, lastEditTime INTEGER)");
        exec_ok(d, "CREATE TRIGGER t AFTER UPDATE OF rating ON Track BEGIN "
                   "UPDATE Track SET lastEditTime=strftime('%s') WHERE ROWID=NEW.ROWID; END");
    } else {
        exec_ok(d, "CREATE TABLE Track(id INTEGER PRIMARY KEY AUTOINCREMENT, path TEXT UNIQUE, filename TEXT, "
                   "fileBytes INTEGER, lastEditTime INTEGER)");
    }
    sqlite3_stmt *st;
    CHECK(sqlite3_prepare_v2(d, "INSERT INTO Information VALUES(1,?1,?2,?3,?4)", -1, &st, NULL) == SQLITE_OK, "prep info");
    sqlite3_bind_text(st, 1, uuid, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 2, maj); sqlite3_bind_int(st, 3, min); sqlite3_bind_int(st, 4, pat);
    step_done(st); sqlite3_finalize(st);
    CHECK(sqlite3_prepare_v2(d, with_rating ? "INSERT INTO Track(path,filename,fileBytes,rating) VALUES(?1,?2,?3,?4)"
                                            : "INSERT INTO Track(path,filename,fileBytes) VALUES(?1,?2,?3)", -1, &st, NULL) == SQLITE_OK, "prep track");
    for(int i = 0; i < n; i++){
        bind_opt_text(st, 1, rows[i].path); bind_opt_text(st, 2, rows[i].filename);
        sqlite3_bind_int64(st, 3, rows[i].bytes);
        if(with_rating) sqlite3_bind_int(st, 4, rows[i].rating);
        step_done(st);
    }
    sqlite3_finalize(st);
    exec_ok(d, "COMMIT");
    CHECK(sqlite3_close(d) == SQLITE_OK, "close engine");
}
#define make_engine(maj, min, pat, uuid, rows) make_engine_x(maj, min, pat, uuid, rows, (int)(sizeof rows / sizeof rows[0]), 1)

/* Disc fixture: SONG(ID, PATH, IS_CUE, IS_ISO) plus ED_DISC_DDL rows. */
static void make_disc_x(const char *const *songs, int ns, const rrow_t *rr, int nr){
    sqlite3 *d; CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "open disc");
    exec_ok(d, "BEGIN");
    exec_ok(d, "CREATE TABLE SONG(ID INTEGER PRIMARY KEY, PATH TEXT, IS_CUE INT, IS_ISO INT)");
    exec_ok(d, ED_DISC_DDL);
    sqlite3_stmt *st;
    CHECK(sqlite3_prepare_v2(d, "INSERT INTO SONG(PATH,IS_CUE,IS_ISO) VALUES(?1,0,0)", -1, &st, NULL) == SQLITE_OK, "prep song");
    for(int i = 0; i < ns; i++){ sqlite3_bind_text(st, 1, songs[i], -1, SQLITE_TRANSIENT); step_done(st); }
    sqlite3_finalize(st);
    CHECK(sqlite3_prepare_v2(d, "INSERT INTO DISKOS_RATINGS(PATH,STARS,BASE,PENDING,UPDATED_AT) VALUES(?1,?2,?3,?4,?5)", -1, &st, NULL) == SQLITE_OK, "prep rating");
    for(int i = 0; i < nr; i++){
        sqlite3_bind_text(st, 1, rr[i].path, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(st, 2, rr[i].stars);
        if(rr[i].base < 0) sqlite3_bind_null(st, 3); else sqlite3_bind_int(st, 3, rr[i].base);
        sqlite3_bind_int(st, 4, rr[i].pending);
        sqlite3_bind_int64(st, 5, rr[i].upd);
        step_done(st);
    }
    sqlite3_finalize(st);
    exec_ok(d, "COMMIT");
    CHECK(sqlite3_close(d) == SQLITE_OK, "close disc");
}
#define make_disc(songs, ratings) make_disc_x(songs, (int)(sizeof songs / sizeof songs[0]), ratings, (int)(sizeof ratings / sizeof ratings[0]))
#define make_disc_norat(songs) make_disc_x(songs, (int)(sizeof songs / sizeof songs[0]), NULL, 0)

static void disc_sql(const char *sql){
    sqlite3 *d; CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "open disc");
    exec_ok(d, sql); sqlite3_close(d);
}
static void engine_sql(const char *sql){
    char p[600]; engine_path(p, sizeof p, "m.db");
    sqlite3 *d; CHECK(sqlite3_open_v2(p, &d, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK, "open engine");
    exec_ok(d, sql); sqlite3_close(d);
}

/* DISKOS_RATINGS row: 1 and fields when present, 0 when absent. base -1 = NULL. */
static int disc_row(const char *path, int *stars, int *base, int *pending, long long *upd){
    sqlite3 *d; CHECK(sqlite3_open_v2(g_disc, &d, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK, "open disc ro");
    sqlite3_stmt *st;
    CHECK(sqlite3_prepare_v2(d, "SELECT STARS,BASE,PENDING,UPDATED_AT FROM DISKOS_RATINGS WHERE PATH=?1", -1, &st, NULL) == SQLITE_OK, "prep row");
    sqlite3_bind_text(st, 1, path, -1, SQLITE_TRANSIENT);
    int found = sqlite3_step(st) == SQLITE_ROW;
    if(found){
        if(stars) *stars = sqlite3_column_int(st, 0);
        if(base) *base = sqlite3_column_type(st, 1) == SQLITE_NULL ? -1 : sqlite3_column_int(st, 1);
        if(pending) *pending = sqlite3_column_int(st, 2);
        if(upd) *upd = sqlite3_column_int64(st, 3);
    }
    sqlite3_finalize(st); sqlite3_close(d);
    return found;
}
static int disc_count(void){
    sqlite3 *d; CHECK(sqlite3_open_v2(g_disc, &d, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK, "open disc ro");
    int n = disc_int(d, "SELECT COUNT(*) FROM DISKOS_RATINGS", -1);
    sqlite3_close(d); return n;
}
static int disc_meta(const char *k, char *out, size_t cap){
    sqlite3 *d; CHECK(sqlite3_open_v2(g_disc, &d, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK, "open disc ro");
    sqlite3_stmt *st; int found = 0;
    CHECK(sqlite3_prepare_v2(d, "SELECT V FROM DISKOS_ENGINE_META WHERE K=?1", -1, &st, NULL) == SQLITE_OK, "prep meta");
    sqlite3_bind_text(st, 1, k, -1, SQLITE_STATIC);
    if(sqlite3_step(st) == SQLITE_ROW){ snprintf(out, cap, "%s", (const char *)sqlite3_column_text(st, 0)); found = 1; }
    sqlite3_finalize(st); sqlite3_close(d); return found;
}
/* Engine rating for an Engine path; -999 when absent. *edit_null (may be NULL) = lastEditTime IS NULL. */
static int eng_rating(const char *epath, int *edit_null){
    char p[600]; engine_path(p, sizeof p, "m.db");
    sqlite3 *d; CHECK(sqlite3_open_v2(p, &d, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK, "open engine ro");
    sqlite3_stmt *st; int v = -999;
    CHECK(sqlite3_prepare_v2(d, "SELECT rating, lastEditTime IS NULL FROM Track WHERE path=?1", -1, &st, NULL) == SQLITE_OK, "prep eng");
    sqlite3_bind_text(st, 1, epath, -1, SQLITE_TRANSIENT);
    if(sqlite3_step(st) == SQLITE_ROW){ v = sqlite3_column_int(st, 0); if(edit_null) *edit_null = sqlite3_column_int(st, 1); }
    sqlite3_finalize(st); sqlite3_close(d); return v;
}
static unsigned char *slurp(const char *path, size_t *n){
    FILE *f = fopen(path, "rb"); CHECK(f, "slurp open");
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)l + 1); CHECK(b, "slurp alloc");
    CHECK(fread(b, 1, (size_t)l, f) == (size_t)l, "slurp read"); fclose(f);
    *n = (size_t)l; return b;
}
/* Snapshot of a file to compare later */
typedef struct { char path[600]; unsigned char *b; size_t n; } snap_t;
static void snap(snap_t *s, const char *path){ snprintf(s->path, sizeof s->path, "%s", path); s->b = slurp(path, &s->n); }
static int snap_same(const snap_t *s){ return file_eq(s->path, s->b, s->n); }
static void snap_engine(snap_t *s){ char p[600]; engine_path(p, sizeof p, "m.db"); snap(s, p); }
static void put_file(const char *path, size_t n){
    char dir[600]; snprintf(dir, sizeof dir, "%s", path);
    char *sl = strrchr(dir, '/'); if(sl){ *sl = 0; char cmd[700]; snprintf(cmd, sizeof cmd, "mkdir -p '%s'", dir); CHECK(system(cmd) == 0, "mkdir"); }
    FILE *f = fopen(path, "wb"); CHECK(f, "put_file");
    for(size_t i = 0; i < n; i++) fputc('x', f);
    fclose(f);
}
static int bak_exists(const char *uuid){
    char p[600], t[300]; snprintf(t, sizeof t, "diskOS/m.db.%s.bak", uuid); engine_path(p, sizeof p, t); return exists(p);
}
static int diskos_dir_exists(void){ char p[600]; engine_path(p, sizeof p, "diskOS"); return exists(p); }

static ed_result run_sync_cfg(ed_abort_fn fn, void *ctx, ed_stats *st){
    ed_config c = { g_card, g_disc, fn, ctx, 1000 };
    return ed_sync(&c, st);
}
static ed_result run_sync(ed_stats *st){ return run_sync_cfg(NULL, NULL, st); }

static void c_sync_no_library(void){
    sync_case("s_nolib");
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t s; snap(&s, g_disc);
    ed_stats st;
    CHECK(run_sync(&st) == ED_NO_LIBRARY, "no library");
    CHECK(snap_same(&s), "song.db unchanged");
    CHECK(!diskos_dir_exists(), "no diskOS folder");
    CASE_DONE();
}

static void c_sync_unknown_schema(void){
    sync_case("s_schema");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    make_engine(3, 1, 0, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t e, d; snap_engine(&e); snap(&d, g_disc);
    ed_stats st;
    CHECK(run_sync(&st) == ED_UNSUPPORTED, "3.1.0 refused");
    CHECK(snap_same(&e), "Engine bytes unchanged");
    CHECK(snap_same(&d), "song.db unchanged");
    CHECK(!diskos_dir_exists(), "no backup");
    char j[600]; engine_path(j, sizeof j, "m.db-journal"); CHECK(!exists(j), "no journal left");
    CASE_DONE();
}

static void c_sync_missing_rating_column(void){
    sync_case("s_norating");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    make_engine_x(3, 0, 3, "u1", er, 1, 0);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t e; snap_engine(&e);
    CHECK(run_sync(NULL) == ED_UNSUPPORTED, "no rating column refused");
    CHECK(snap_same(&e), "Engine bytes unchanged");
    int pend = -1; CHECK(disc_row(cp("/M/a.mp3"), NULL, NULL, &pend, NULL) && pend == 1, "still pending");
    CASE_DONE();
}

static void c_sync_first_pull(void){
    sync_case("s_pull");
    erow_t er[] = { { "../MUZYKA/a.mp3", "a.mp3", 10, 100 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/muzyka/a.mp3") };
    make_disc_norat(songs);
    snap_t e; snap_engine(&e);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/muzyka/a.mp3"), &s, &b, &p, NULL), "row inserted under the Disc's own path");
    CHECK(s == 5 && b == 5 && p == 0, "stars 5, base 5, not pending");
    CHECK(st.pulled == 1 && st.written == 0 && st.engine_won == 0 && st.unmatched == 0, "stats");
    CHECK(snap_same(&e), "Engine unchanged");
    CHECK(!diskos_dir_exists(), "no backup without a write");
    char m[64]; CHECK(disc_meta("engine_uuid", m, sizeof m) && !strcmp(m, "u1"), "uuid stored");
    CASE_DONE();
}

static void c_sync_writes_new_rating(void){
    sync_case("s_write");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t e; snap_engine(&e);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    int en = -1;
    CHECK(eng_rating("../M/a.mp3", &en) == 60 && en == 0, "Engine 60, lastEditTime set by Engine's trigger");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 3 && b == 3 && p == 0, "Disc synced");
    CHECK(st.written == 1 && st.pulled == 0 && st.engine_won == 0, "stats");
    char bak[600]; engine_path(bak, sizeof bak, "diskOS/m.db.u1.bak");
    CHECK(file_eq(bak, e.b, e.n), ".bak equals the pre-pass file");
    CASE_DONE();
}

static void c_sync_mixstream_wins_new(void){
    sync_case("s_win_new");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 80 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 4 && b == 4 && p == 0, "Disc takes 4");
    CHECK(eng_rating("../M/a.mp3", NULL) == 80, "Engine 80");
    CHECK(st.engine_won == 1 && st.written == 0, "stats");
    CHECK(!diskos_dir_exists(), "no write, no backup");
    CASE_DONE();
}

static void c_sync_writes_when_engine_unchanged(void){
    sync_case("s_write_same");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 100 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 2, 5, 1, 100 } };
    make_disc(songs, rr);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    CHECK(eng_rating("../M/a.mp3", NULL) == 40, "Engine 40");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 2 && b == 2 && p == 0, "Disc synced");
    CHECK(st.written == 1, "written");
    CASE_DONE();
}

static void c_sync_mixstream_wins_changed(void){
    sync_case("s_win_changed");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 60 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 2, 5, 1, 100 } };
    make_disc(songs, rr);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 3 && b == 3 && p == 0, "Disc takes 3");
    CHECK(eng_rating("../M/a.mp3", NULL) == 60, "Engine 60");
    CHECK(st.engine_won == 1 && st.written == 0, "stats");
    CASE_DONE();
}

static void c_sync_clear(void){
    sync_case("s_clear");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 100 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 0, 5, 1, 100 } };
    make_disc(songs, rr);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    CHECK(eng_rating("../M/a.mp3", NULL) == 0, "Engine cleared to 0");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 0 && b == 0 && p == 0, "Disc synced");
    CHECK(st.written == 1, "written");
    CASE_DONE();
}

static void c_sync_skips_null_and_bad_paths(void){
    sync_case("s_badpaths");
    erow_t er[] = {
        { NULL, "stream", 10, 100 },                              /* Beatport LINK row */
        { "../../x.mp3", "x.mp3", 10, 100 },
        { "/abs/x.mp3", "x.mp3", 10, 100 },
        { "../Engine Library/Music/t.mp3", "t.mp3", 10, 100 },    /* resolvable, never matched */
        { "../M/c.flac", "c.flac", 10, 100 },                     /* the Disc has it only as a CUE sheet */
    };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/x.mp3"), "/abs/x.mp3", cp("/Engine Library/Music/t.mp3") };
    rrow_t rr[] = { { cp("/Engine Library/Music/t.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    disc_sql("INSERT INTO SONG(PATH,IS_CUE,IS_ISO) VALUES('" CARD_BASE "/s_badpaths/M/c.flac',1,0)");
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    CHECK(st.pulled == 0 && st.written == 0 && st.engine_won == 0, "nothing synced");
    CHECK(st.unmatched == 2, "NULL and malformed paths not counted; Engine Library and CUE rows unmatched");
    CHECK(disc_count() == 1, "no rows pulled");
    int s = -1, p = -1;
    CHECK(disc_row(cp("/Engine Library/Music/t.mp3"), &s, NULL, &p, NULL) && s == 3 && p == 1, "Engine Library song untouched");
    CHECK(eng_rating("../Engine Library/Music/t.mp3", NULL) == 100, "and never written");
    CASE_DONE();
}

static void c_sync_wildcard_names(void){
    sync_case("s_wild");
    erow_t er[] = { { "../M/100%_mix.mp3", "100%_mix.mp3", 10, 100 }, { "../M/a_b.mp3", "a_b.mp3", 10, 80 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/100X_mix.mp3"), cp("/M/100%_mix.mp3"), cp("/M/100%Zmix.mp3"),
                            cp("/M/axb.mp3"), cp("/M/a_b.mp3"), cp("/M/A_B.mp3x") };
    make_disc_norat(songs);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    int s = -1;
    CHECK(disc_row(cp("/M/100%_mix.mp3"), &s, NULL, NULL, NULL) && s == 5, "100% file");
    CHECK(disc_row(cp("/M/a_b.mp3"), &s, NULL, NULL, NULL) && s == 4, "a_b file");
    CHECK(disc_count() == 2 && st.pulled == 2 && st.unmatched == 0, "only those two");
    CASE_DONE();
}

static void c_sync_fallback_unique(void){
    /* 1: moved file, one same-name same-size candidate -> matched */
    sync_case("s_fb1");
    erow_t er[] = { { "../OLD/x.mp3", "x.mp3", 1234, 60 } };
    make_engine(3, 0, 3, "u1", er);
    put_file(cp("/NEW/X.MP3"), 1234);
    const char *songs[] = { cp("/NEW/X.MP3") };
    make_disc_norat(songs);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok 1");
    int s = -1;
    CHECK(disc_row(cp("/NEW/X.MP3"), &s, NULL, NULL, NULL) && s == 3 && st.unmatched == 0, "fallback match");

    /* 2: two candidates of that name and size -> unmatched */
    sync_case("s_fb2");
    make_engine(3, 0, 3, "u1", er);
    put_file(cp("/NEW/X.MP3"), 1234); put_file(cp("/NEW2/X.MP3"), 1234);
    const char *songs2[] = { cp("/NEW/X.MP3"), cp("/NEW2/X.MP3") };
    make_disc_norat(songs2);
    CHECK(run_sync(&st) == ED_OK, "ok 2");
    CHECK(disc_count() == 0 && st.unmatched == 1, "ambiguous fallback refused");

    /* 3: same name, other size -> unmatched; fileBytes 0 never falls back */
    sync_case("s_fb3");
    erow_t er3[] = { { "../OLD/x.mp3", "x.mp3", 1234, 60 }, { "../OLD/y.mp3", "y.mp3", 0, 60 } };
    make_engine(3, 0, 3, "u1", er3);
    put_file(cp("/NEW/X.MP3"), 1000); put_file(cp("/NEW/y.mp3"), 0);
    const char *songs3[] = { cp("/NEW/X.MP3"), cp("/NEW/y.mp3") };
    make_disc_norat(songs3);
    CHECK(run_sync(&st) == ED_OK, "ok 3");
    CHECK(disc_count() == 0 && st.unmatched == 2, "size mismatch and zero fileBytes unmatched");

    /* 4: the only candidate already belongs to another Engine row by path -> unmatched */
    sync_case("s_fb4");
    erow_t er4[] = { { "../NEW/x.mp3", "x.mp3", 1234, 100 }, { "../OLD/x.mp3", "x.mp3", 1234, 20 } };
    make_engine(3, 0, 3, "u1", er4);
    put_file(cp("/NEW/x.mp3"), 1234);
    const char *songs4[] = { cp("/NEW/x.mp3") };
    make_disc_norat(songs4);
    CHECK(run_sync(&st) == ED_OK, "ok 4");
    CHECK(disc_row(cp("/NEW/x.mp3"), &s, NULL, NULL, NULL) && s == 5, "path match kept");
    CHECK(st.unmatched == 1 && st.pulled == 1, "fallback does not steal a matched file");
    CASE_DONE();
}

static void c_sync_ambiguous_match_skipped(void){
    sync_case("s_ambig");
    erow_t er[] = {
        { "../M/a.mp3", "a.mp3", 10, 100 }, { "../m/A.mp3", "A.mp3", 10, 20 },   /* two Engine rows, one Disc file */
        { "../N/b.mp3", "b.mp3", 10, 100 },                                      /* one Engine row, two Disc paths */
    };
    make_engine(3, 0, 3, "u1", er);
    put_file(cp("/N/b.mp3"), 10);
    const char *songs[] = { cp("/M/a.mp3"), cp("/N/b.mp3"), cp("/n/B.mp3") };
    make_disc_norat(songs);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    CHECK(st.unmatched == 3 && st.pulled == 0, "ambiguous rows match nothing");
    CHECK(disc_count() == 0, "nothing pulled");
    CASE_DONE();
}

static void c_sync_equal_value_not_written(void){
    sync_case("s_equal");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 60 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, 3, 1, 100 } };
    make_disc(songs, rr);
    snap_t e; snap_engine(&e);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    CHECK(st.written == 0 && snap_same(&e), "Engine already holds 60: no write");
    CHECK(!diskos_dir_exists(), "so no backup either");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 3 && b == 3 && p == 0, "Disc marked synced");
    CASE_DONE();
}

static void c_sync_new_library_keeps_disc(void){
    sync_case("s_newlib1");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    make_engine(3, 0, 3, "B", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 4, 4, 0, 100 } };
    make_disc(songs, rr);
    disc_sql("INSERT INTO DISKOS_ENGINE_META(K,V) VALUES('engine_uuid','A')");
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok 1");
    CHECK(eng_rating("../M/a.mp3", NULL) == 80, "fresh library's 0 does not wipe the Disc: Engine gets 80");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 4 && b == 4 && p == 0, "Disc synced");
    char m[64]; CHECK(disc_meta("engine_uuid", m, sizeof m) && !strcmp(m, "B"), "new uuid stored");
    CHECK(bak_exists("B"), "backup of the new library");

    sync_case("s_newlib2");
    erow_t er2[] = { { "../M/a.mp3", "a.mp3", 10, 20 } };
    make_engine(3, 0, 3, "B", er2);
    const char *songs2[] = { cp("/M/a.mp3") };
    rrow_t rr2[] = { { cp("/M/a.mp3"), 4, 4, 0, 100 } };
    make_disc(songs2, rr2);
    disc_sql("INSERT INTO DISKOS_ENGINE_META(K,V) VALUES('engine_uuid','A')");
    CHECK(run_sync(&st) == ED_OK, "ok 2");
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 1 && b == 1 && p == 0, "rated in the new library: Engine wins");
    CHECK(eng_rating("../M/a.mp3", NULL) == 20 && st.engine_won == 1, "Engine kept");
    CASE_DONE();
}

static void c_sync_new_library_unmatched_stays_pending(void){
    sync_case("s_newlib_later");
    erow_t er[] = { { "../M/other.mp3", "other.mp3", 10, 0 } };
    make_engine(3, 0, 3, "B", er);
    const char *songs[] = { cp("/M/a.mp3"), cp("/M/other.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 4, 4, 0, 100 } };
    make_disc(songs, rr);
    disc_sql("INSERT INTO DISKOS_ENGINE_META(K,V) VALUES('engine_uuid','A')");
    CHECK(run_sync(NULL) == ED_OK, "ok 1");
    int s = -1, b = 0, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 4 && b == -1 && p == 1, "unknown to the new library: BASE NULL, pending");
    /* the new library learns the track later, unrated */
    engine_sql("INSERT INTO Track(path,filename,fileBytes,rating) VALUES('../M/a.mp3','a.mp3',10,0)");
    char p2[600]; engine_path(p2, sizeof p2, "m.db");
    struct timespec later[2] = {{0, UTIME_OMIT}, {2000000000, 0}};
    CHECK(utimensat(AT_FDCWD, p2, later, 0) == 0, "bump mtime");
    CHECK(run_sync(NULL) == ED_OK, "ok 2");
    CHECK(eng_rating("../M/a.mp3", NULL) == 80, "Disc rating delivered, not wiped by the new library's 0");
    CASE_DONE();
}

static void c_sync_unchanged_skips(void){
    sync_case("s_unchanged");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 100 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    make_disc_norat(songs);
    CHECK(run_sync(NULL) == ED_OK, "first pass");
    char p[600]; engine_path(p, sizeof p, "m.db");
    struct stat a, b;
    CHECK(stat(p, &a) == 0, "stat");
    ed_stats st;
    CHECK(run_sync(&st) == ED_UNCHANGED, "second pass unchanged");
    CHECK(stat(p, &b) == 0 && a.st_mtim.tv_sec == b.st_mtim.tv_sec && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec, "Engine mtime unchanged");
    /* Engine is not even opened: garbage of the same size and mtime still reads as unchanged */
    size_t n = (size_t)a.st_size; unsigned char *junk = malloc(n); CHECK(junk, "alloc");
    memset(junk, 0xA5, n);
    FILE *f = fopen(p, "r+b"); CHECK(f, "reopen"); CHECK(fwrite(junk, 1, n, f) == n, "overwrite"); fclose(f); free(junk);
    struct timespec ts[2] = { a.st_atim, a.st_mtim };
    CHECK(utimensat(AT_FDCWD, p, ts, 0) == 0, "restore mtime");
    CHECK(run_sync(&st) == ED_UNCHANGED, "Engine not opened");
    /* a real change (new mtime) runs a full pass */
    erow_t er2[] = { { "../M/a.mp3", "a.mp3", 10, 40 } };
    make_engine(3, 0, 3, "u1", er2);
    struct timespec later[2] = {{0, UTIME_OMIT}, {a.st_mtim.tv_sec + 10, 0}};
    CHECK(utimensat(AT_FDCWD, p, later, 0) == 0, "bump mtime");
    CHECK(run_sync(&st) == ED_OK && st.pulled == 1, "changed library pulled");
    int s = -1; CHECK(disc_row(cp("/M/a.mp3"), &s, NULL, NULL, NULL) && s == 2, "new value");
    CASE_DONE();
}

static ed_result run_sync_at(int64_t now, ed_stats *st){
    ed_config c = { g_card, g_disc, NULL, NULL, now };
    return ed_sync(&c, st);
}

static void c_sync_unchanged_with_stale_pending_skips(void){
    sync_case("s_stale");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 100 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3"), cp("/M/z.mp3") };
    rrow_t rr[] = { { cp("/M/z.mp3"), 4, -1, 1, 100 } };   /* rated on the Disc, unknown to Engine */
    make_disc(songs, rr);
    ed_stats st;
    CHECK(run_sync_at(1000, &st) == ED_OK && st.pulled == 1, "first pass");
    int p = -1;
    CHECK(disc_row(cp("/M/z.mp3"), NULL, NULL, &p, NULL) && p == 1, "z stays pending");
    CHECK(run_sync_at(1010, &st) == ED_UNCHANGED, "a pending row the last pass already saw does not force a pass");
    /* a rating made in the second the last pass started still counts as new */
    sqlite3 *d; CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "open disc");
    CHECK(ed_rating_set(d, cp("/M/z.mp3"), 3, 1000) == 1, "rate"); sqlite3_close(d);
    CHECK(run_sync_at(1020, &st) == ED_OK, "new rating forces a pass");
    CHECK(run_sync_at(1030, &st) == ED_UNCHANGED, "then skips again");
    CHECK(run_sync_at(500, &st) == ED_OK, "a clock set back never skips");
    CASE_DONE();
}

static void c_sync_new_song_triggers_pull(void){
    sync_case("s_newsong");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 100 }, { "../M/b.mp3", "b.mp3", 10, 80 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    make_disc_norat(songs);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK && st.pulled == 1 && st.unmatched == 1, "first pass");
    CHECK(run_sync(&st) == ED_UNCHANGED, "nothing changed");
    snap_t e; snap_engine(&e);
    char mp[600]; engine_path(mp, sizeof mp, "m.db");
    struct stat a, b; CHECK(stat(mp, &a) == 0, "stat");
    disc_sql("INSERT INTO SONG(PATH,IS_CUE,IS_ISO) VALUES('" CARD_BASE "/s_newsong/M/b.mp3',0,0)");
    CHECK(run_sync(&st) == ED_OK && st.pulled == 1 && st.unmatched == 0, "newly scanned song pulled");
    int s = -1; CHECK(disc_row(cp("/M/b.mp3"), &s, NULL, NULL, NULL) && s == 4, "4 stars from Engine");
    CHECK(stat(mp, &b) == 0 && a.st_mtim.tv_sec == b.st_mtim.tv_sec && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec && snap_same(&e), "m.db untouched");
    CASE_DONE();
}

static char g_hook_path[600];
static int g_hook_ui_style;
static void hook_change_row(sqlite3 *disc){
    if(g_hook_ui_style){ CHECK(ed_rating_set(disc, g_hook_path, 1, 101) == 1, "hook rating_set"); return; }
    sqlite3_stmt *st;
    CHECK(sqlite3_prepare_v2(disc, "UPDATE DISKOS_RATINGS SET STARS=1, UPDATED_AT=UPDATED_AT+1 WHERE PATH=?1", -1, &st, NULL) == SQLITE_OK, "hook prep");
    sqlite3_bind_text(st, 1, g_hook_path, -1, SQLITE_TRANSIENT);
    CHECK(sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(disc) == 1, "hook update");
    sqlite3_finalize(st);
}

static void c_sync_keeps_change_made_during_pass(void){
    sync_case("s_during");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snprintf(g_hook_path, sizeof g_hook_path, "%s", cp("/M/a.mp3"));
    ed_test_before_disc_commit = hook_change_row;
    CHECK(run_sync(NULL) == ED_OK, "ok");
    ed_test_before_disc_commit = NULL;
    CHECK(eng_rating("../M/a.mp3", NULL) == 60, "Engine got the value read at the start");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 1 && p == 1, "change made during the pass stays pending");
    CHECK(b == 3, "BASE records what Engine now holds");
    CHECK(run_sync(NULL) == ED_OK, "next pass");
    CHECK(eng_rating("../M/a.mp3", NULL) == 20, "the newer Disc change reaches Engine");
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 1 && b == 1 && p == 0, "then synced");
    CASE_DONE();
}

static void c_sync_keeps_change_during_pull(void){
    sync_case("s_during_pull");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 100 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 4, 4, 0, 100 } };
    make_disc(songs, rr);
    snprintf(g_hook_path, sizeof g_hook_path, "%s", cp("/M/a.mp3"));
    g_hook_ui_style = 1;
    ed_test_before_disc_commit = hook_change_row;
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    ed_test_before_disc_commit = NULL;
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 1 && p == 1 && b == 5, "pull did not overwrite the new rating");
    CHECK(st.pulled == 0, "nothing pulled");
    CHECK(run_sync(NULL) == ED_OK, "next pass");
    CHECK(eng_rating("../M/a.mp3", NULL) == 20, "the Disc change reaches Engine");
    CASE_DONE();
}

static void c_sync_corrupt_engine_is_error(void){
    sync_case("s_corrupt");
    unsigned char *junk = write_db(4096);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t d; snap(&d, g_disc);
    ed_stats st;
    CHECK(run_sync(&st) == ED_ERROR, "garbage is an error");
    CHECK(snap_same(&d), "Disc unchanged");
    char p[600]; engine_path(p, sizeof p, "m.db"); CHECK(file_eq(p, junk, 4096), "m.db untouched");
    CHECK(!diskos_dir_exists(), "no backup");
    free(junk); CASE_DONE();
}

/* Hold a lock on path in a child process until the returned fd is closed. sql opens the transaction:
 * LOCK_EXCLUSIVE, LOCK_RESERVED (a writer, as a running scan holds song.db) or LOCK_SHARED (a reader). */
#define LOCK_EXCLUSIVE "BEGIN EXCLUSIVE"
#define LOCK_RESERVED  "BEGIN IMMEDIATE"
#define LOCK_SHARED    "BEGIN; SELECT COUNT(*) FROM sqlite_master"
static pid_t hold_lock(const char *path, const char *sql, int *release_fd){
    int up[2], down[2];
    CHECK(pipe(up) == 0 && pipe(down) == 0, "pipes");
    fflush(NULL);
    pid_t pid = fork(); CHECK(pid >= 0, "fork");
    if(pid == 0){
        close(up[0]); close(down[1]);
        sqlite3 *d;
        if(sqlite3_open_v2(path, &d, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) _exit(1);
        if(sqlite3_exec(d, sql, 0, 0, 0) != SQLITE_OK) _exit(1);
        char c = 1; if(write(up[1], &c, 1) != 1) _exit(1);
        while(read(down[0], &c, 1) > 0){}
        sqlite3_exec(d, "ROLLBACK", 0, 0, 0); sqlite3_close(d);
        _exit(0);
    }
    close(up[1]); close(down[0]);
    char c; CHECK(read(up[0], &c, 1) == 1, "child holds the lock");
    close(up[0]);
    *release_fd = down[1];
    return pid;
}
static double now_s(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

static void c_sync_busy_engine_is_busy(void){
    sync_case("s_busy_eng");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t d; snap(&d, g_disc);
    char p[600]; engine_path(p, sizeof p, "m.db");
    int rel; pid_t pid = hold_lock(p, LOCK_EXCLUSIVE, &rel);
    double t0 = now_s();
    ed_result r = run_sync(NULL);
    double dt = now_s() - t0;
    close(rel); waitpid(pid, NULL, 0);
    CHECK(r == ED_BUSY, "busy");
    CHECK(dt < 3.0, "within 3 s");
    CHECK(snap_same(&d), "Disc unchanged");
    CHECK(eng_rating("../M/a.mp3", NULL) == 0, "Engine unchanged");
    CASE_DONE();
}

static void c_sync_busy_disc_is_busy(void){
    sync_case("s_busy_disc");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t e; snap_engine(&e);
    int rel; pid_t pid = hold_lock(g_disc, LOCK_EXCLUSIVE, &rel);
    double t0 = now_s();
    ed_result r = run_sync(NULL);
    double dt = now_s() - t0;
    close(rel); waitpid(pid, NULL, 0);
    CHECK(r == ED_BUSY && dt < 3.0, "busy within 3 s");
    CHECK(snap_same(&e), "Engine unchanged");
    int p = -1; CHECK(disc_row(cp("/M/a.mp3"), NULL, NULL, &p, NULL) && p == 1, "still pending");
    CASE_DONE();
}

/* Fixture for the write-phase cases: a (pending 3, Engine 0) needs an Engine write, b (Engine 5) a pull. */
static void write_phase_fixture(const char *name){
    sync_case(name);
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 }, { "../M/b.mp3", "b.mp3", 10, 100 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3"), cp("/M/b.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
}

static void c_sync_disc_write_locked_writes_nothing(void){
    /* A scan holds song.db's write lock (RESERVED) for the whole pass: reads still work, so the pass gets as
     * far as the write phase. Neither side may be written. */
    write_phase_fixture("s_busy_disc_reserved");
    snap_t e, d; snap_engine(&e); snap(&d, g_disc);
    int rel; pid_t pid = hold_lock(g_disc, LOCK_RESERVED, &rel);
    ed_stats st;
    double t0 = now_s();
    ed_result r = run_sync(&st);
    double dt = now_s() - t0;
    close(rel); waitpid(pid, NULL, 0);
    CHECK(r == ED_BUSY && dt < 3.0, "busy within 3 s");
    CHECK(snap_same(&e), "Engine bytes unchanged");
    CHECK(snap_same(&d), "song.db unchanged");
    CHECK(st.written == 0 && st.pulled == 0, "nothing counted");
    CHECK(run_sync(&st) == ED_OK && st.written == 1 && st.pulled == 1, "retry once the scan is done");
    CHECK(eng_rating("../M/a.mp3", NULL) == 60, "written on the retry");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 3 && b == 3 && p == 0, "Disc synced on the retry");
    CASE_DONE();
}

static void c_sync_engine_commit_busy_rolls_back_disc(void){
    /* A reader holds m.db for the whole pass: Engine's COMMIT cannot get its lock. The Disc must be rolled
     * back with it. */
    write_phase_fixture("s_eng_commit_busy");
    snap_t e, d; snap_engine(&e); snap(&d, g_disc);
    char mp[600]; engine_path(mp, sizeof mp, "m.db");
    int rel; pid_t pid = hold_lock(mp, LOCK_SHARED, &rel);
    ed_stats st;
    double t0 = now_s();
    ed_result r = run_sync(&st);
    double dt = now_s() - t0;
    close(rel); waitpid(pid, NULL, 0);
    CHECK(r == ED_BUSY && dt < 3.0, "busy within 3 s");
    CHECK(snap_same(&e), "Engine bytes unchanged");
    CHECK(snap_same(&d), "song.db rolled back");
    CHECK(st.written == 0 && st.pulled == 0, "nothing counted");
    char j[600]; engine_path(j, sizeof j, "m.db-journal"); CHECK(!exists(j), "no journal left");
    CHECK(run_sync(&st) == ED_OK && eng_rating("../M/a.mp3", NULL) == 60, "retry writes");
    CASE_DONE();
}

static void c_sync_disc_commit_busy_after_engine_commit(void){
    /* The one case that leaves Engine written and the Disc not: a reader holds song.db past the busy timeout
     * so the Disc's COMMIT, the last step, fails after Engine's. The next pass settles on Engine's value. */
    write_phase_fixture("s_disc_commit_busy");
    snap_t d; snap(&d, g_disc);
    int rel; pid_t pid = hold_lock(g_disc, LOCK_SHARED, &rel);
    ed_stats st;
    ed_result r = run_sync(&st);
    close(rel); waitpid(pid, NULL, 0);
    CHECK(r == ED_BUSY, "busy");
    CHECK(eng_rating("../M/a.mp3", NULL) == 60 && st.written == 1, "Engine written, and the summary says so");
    CHECK(snap_same(&d), "song.db rolled back");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 3 && b == -1 && p == 1, "row still pending");
    CHECK(run_sync(&st) == ED_OK && st.written == 0, "next pass writes nothing more");
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 3 && b == 3 && p == 0, "and settles on Engine's 3");
    CHECK(disc_row(cp("/M/b.mp3"), &s, NULL, NULL, NULL) && s == 5, "pull done too");
    CASE_DONE();
}

static void c_sync_insert_conflict_keeps_disc_rating(void){
    /* b is pulled (no Disc row) while the UI rates it during the pass: the insert conflicts and the new
     * rating stays pending, with BASE = Engine's value, so the next pass delivers it. a is written meanwhile. */
    write_phase_fixture("s_insert_conflict");
    snprintf(g_hook_path, sizeof g_hook_path, "%s", cp("/M/b.mp3"));
    g_hook_ui_style = 1;
    ed_test_before_disc_commit = hook_change_row;
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK, "ok");
    ed_test_before_disc_commit = NULL;
    CHECK(eng_rating("../M/a.mp3", NULL) == 60 && st.written == 1, "a written");
    CHECK(eng_rating("../M/b.mp3", NULL) == 100, "b untouched in Engine");
    int s = -1, b = -1, p = -1;
    CHECK(disc_row(cp("/M/b.mp3"), &s, &b, &p, NULL) && s == 1 && b == 5 && p == 1, "new rating kept pending, BASE 5");
    CHECK(st.pulled == 0, "the conflicting insert is not a pull");
    CHECK(disc_row(cp("/M/a.mp3"), &s, &b, &p, NULL) && s == 3 && b == 3 && p == 0, "a synced");
    char fp[64]; CHECK(disc_meta("disc_fingerprint", fp, sizeof fp) && !fp[0], "the next pass cannot skip");
    CHECK(run_sync(&st) == ED_OK && st.written == 1, "next pass");
    CHECK(eng_rating("../M/b.mp3", NULL) == 20, "the Disc rating reaches Engine");
    CHECK(disc_row(cp("/M/b.mp3"), &s, &b, &p, NULL) && s == 1 && b == 1 && p == 0, "then synced");
    CASE_DONE();
}

static int g_abort_at, g_abort_n;
static int abort_from_call(void *ctx){ (void)ctx; return ++g_abort_n >= g_abort_at; }   /* stays set, as an export does */
static void c_sync_abort_writes_nothing(void){
    /* Abort at every point abort_fn is consulted in a pass that needs a write and a fresh backup of a
     * 3-chunk m.db: before the backup, before each chunk, and after the copy is complete. */
    char part[600];
    int after_copy = 0;
    for(g_abort_at = 1; ; g_abort_at++){
        CHECK(g_abort_at < 50, "bounded");
        write_phase_fixture("s_abort");
        engine_sql("CREATE TABLE pad(x); INSERT INTO pad VALUES(zeroblob(2500000))");
        snap_t e, d; snap_engine(&e); snap(&d, g_disc);
        g_abort_n = 0;
        ed_stats st;
        ed_result r = run_sync_cfg(abort_from_call, NULL, &st);
        if(r == ED_OK){
            CHECK(g_abort_n < g_abort_at, "every abort was honoured");
            free(e.b); free(d.b);
            break;
        }
        CHECK(r == ED_ABORTED, "aborted");
        CHECK(snap_same(&e) && snap_same(&d), "nothing written on either side");
        CHECK(st.written == 0 && st.pulled == 0, "nothing counted");
        engine_path(part, sizeof part, "diskOS/m.db.u1.bak.part");
        CHECK(!exists(part), "no partial copy");
        if(bak_exists("u1")) after_copy = 1;
        free(e.b); free(d.b);
    }
    CHECK(g_abort_at >= 6, "abort_fn consulted before the backup, before each of 4 reads, and after");
    CHECK(after_copy, "an abort after the copy completed still writes nothing");
    CHECK(eng_rating("../M/a.mp3", NULL) == 60, "written once nothing aborts");
    CASE_DONE();
}

static void c_sync_wal_refused(void){
    const char *songs[] = { "/nowhere" };
    rrow_t rr[] = { { "/nowhere", 3, -1, 1, 100 } };
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    char wal[600], shm[600];
    /* 1: a non-empty -wal next to a rollback-journal file */
    sync_case("s_wal1");
    make_engine(3, 0, 3, "u1", er); make_disc(songs, rr);
    engine_path(wal, sizeof wal, "m.db-wal"); engine_path(shm, sizeof shm, "m.db-shm");
    put_file(wal, 4096);
    snap_t e, w; snap_engine(&e); snap(&w, wal);
    CHECK(run_sync(NULL) == ED_UNSUPPORTED, "non-empty -wal refused");
    CHECK(snap_same(&e) && snap_same(&w) && !exists(shm), "no checkpoint, nothing written");
    /* 2: an empty -wal: SQLite would open it and run in WAL mode, so it is refused too */
    sync_case("s_wal2");
    make_engine(3, 0, 3, "u1", er); make_disc(songs, rr);
    engine_path(wal, sizeof wal, "m.db-wal"); engine_path(shm, sizeof shm, "m.db-shm");
    put_file(wal, 0);
    snap_engine(&e);
    CHECK(run_sync(NULL) == ED_UNSUPPORTED, "empty -wal refused");
    struct stat s; CHECK(stat(wal, &s) == 0 && s.st_size == 0 && !exists(shm) && snap_same(&e), "left as found");
    /* 3: a WAL-mode library with no -wal on disk */
    sync_case("s_wal3");
    make_engine(3, 0, 3, "u1", er); make_disc(songs, rr);
    engine_path(wal, sizeof wal, "m.db-wal"); engine_path(shm, sizeof shm, "m.db-shm");
    engine_sql("PRAGMA journal_mode=WAL");
    CHECK(!exists(wal), "fixture closed cleanly");
    snap_engine(&e);
    CHECK(run_sync(NULL) == ED_UNSUPPORTED, "WAL-mode library refused");
    CHECK(snap_same(&e) && !exists(wal) && !exists(shm), "SQLite never opened it");
    CASE_DONE();
}

static void c_sync_hot_journal_rolled_back_first(void){
    sync_case("s_hotjournal");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t orig; snap_engine(&orig);
    char p[600], j[600]; engine_path(p, sizeof p, "m.db"); engine_path(j, sizeof j, "m.db-journal");
    /* a writer dies mid-transaction after spilling pages into m.db */
    fflush(NULL);
    pid_t pid = fork(); CHECK(pid >= 0, "fork");
    if(pid == 0){
        sqlite3 *d;
        if(sqlite3_open_v2(p, &d, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) _exit(1);
        if(sqlite3_exec(d, "PRAGMA cache_size=10; BEGIN; UPDATE Track SET rating=100; CREATE TABLE junk(x);"
                           "WITH RECURSIVE c(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM c WHERE i<2000) "
                           "INSERT INTO junk SELECT randomblob(1000) FROM c;", 0, 0, 0) != SQLITE_OK) _exit(1);
        _exit(0);
    }
    int ws = 0; waitpid(pid, &ws, 0); CHECK(WIFEXITED(ws) && WEXITSTATUS(ws) == 0, "writer ran");
    CHECK(exists(j) && !snap_same(&orig), "hot journal and a half-written m.db");
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK && st.written == 1, "ok");
    char bak[600]; engine_path(bak, sizeof bak, "diskOS/m.db.u1.bak");
    CHECK(file_eq(bak, orig.b, orig.n), "backup is the rolled-back file, not the half-written one");
    CHECK(!exists(j), "journal gone");
    CHECK(eng_rating("../M/a.mp3", NULL) == 60, "rating written after recovery");
    CASE_DONE();
}

static int g_abort_calls;
static int abort_edit_engine(void *ctx){
    (void)ctx;
    if(g_abort_calls++ == 0) engine_sql("UPDATE Track SET rating=100 WHERE path='../M/a.mp3'");
    return 0;
}
static void c_sync_engine_changed_during_pass_is_busy(void){
    sync_case("s_eng_changed");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t d; snap(&d, g_disc);
    CHECK(run_sync_cfg(abort_edit_engine, NULL, NULL) == ED_BUSY, "changed under us: retry later");
    CHECK(g_abort_calls >= 1, "abort_fn consulted");
    CHECK(eng_rating("../M/a.mp3", NULL) == 100, "the other writer's value stands");
    CHECK(snap_same(&d), "Disc unchanged");
    CASE_DONE();
}

static void c_sync_backup_refused_writes_nothing(void){
    sync_case("s_nospace");
    erow_t er[] = { { "../M/a.mp3", "a.mp3", 10, 0 }, { "../M/b.mp3", "b.mp3", 10, 100 } };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/M/a.mp3"), cp("/M/b.mp3") };
    rrow_t rr[] = { { cp("/M/a.mp3"), 3, -1, 1, 100 } };
    make_disc(songs, rr);
    snap_t e, d; snap_engine(&e); snap(&d, g_disc);
    ed_test_free_bytes = 0;
    CHECK(run_sync(NULL) == ED_NO_SPACE, "no space");
    CHECK(snap_same(&e) && snap_same(&d), "nothing written on either side");
    ed_test_free_bytes = -1;
    CHECK(run_sync(NULL) == ED_OK, "retry once space appears");
    CHECK(eng_rating("../M/a.mp3", NULL) == 60, "written");
    int s = -1; CHECK(disc_row(cp("/M/b.mp3"), &s, NULL, NULL, NULL) && s == 5, "pulled");
    CASE_DONE();
}

static void c_sync_20k_rows_under_1s(void){
    sync_case("s_20k");
    enum { N = 20000, PENDING = 100 };
    char p[600], buf[600];
    engine_path(p, sizeof p, "m.db"); unlink(p);
    sqlite3 *d; CHECK(sqlite3_open(p, &d) == SQLITE_OK, "open engine");
    exec_ok(d, "BEGIN");
    exec_ok(d, "CREATE TABLE Information(id INTEGER PRIMARY KEY, uuid TEXT, schemaVersionMajor INTEGER, "
               "schemaVersionMinor INTEGER, schemaVersionPatch INTEGER)");
    exec_ok(d, "CREATE TABLE Track(id INTEGER PRIMARY KEY AUTOINCREMENT, path TEXT UNIQUE, filename TEXT, "
               "fileBytes INTEGER, rating INTEGER, lastEditTime INTEGER)");
    exec_ok(d, "CREATE TRIGGER t AFTER UPDATE OF rating ON Track BEGIN "
               "UPDATE Track SET lastEditTime=strftime('%s') WHERE ROWID=NEW.ROWID; END");
    exec_ok(d, "INSERT INTO Information VALUES(1,'big',3,0,3)");
    sqlite3_stmt *st;
    CHECK(sqlite3_prepare_v2(d, "INSERT INTO Track(path,filename,fileBytes,rating) VALUES(?1,?2,?3,?4)", -1, &st, NULL) == SQLITE_OK, "prep");
    for(int i = 0; i < N; i++){
        snprintf(buf, sizeof buf, "../Music/Artist %d/Łąka %05d.MP3", i % 300, i);
        sqlite3_bind_text(st, 1, buf, -1, SQLITE_TRANSIENT);
        snprintf(buf, sizeof buf, "Łąka %05d.MP3", i);
        sqlite3_bind_text(st, 2, buf, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(st, 3, 1000 + i);
        sqlite3_bind_int(st, 4, (i % 6) * 20);
        step_done(st);
    }
    sqlite3_finalize(st);
    exec_ok(d, "COMMIT"); sqlite3_close(d);

    CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "open disc");
    exec_ok(d, "BEGIN");
    exec_ok(d, "CREATE TABLE SONG(ID INTEGER PRIMARY KEY, PATH TEXT, IS_CUE INT, IS_ISO INT)");
    exec_ok(d, ED_DISC_DDL);
    CHECK(sqlite3_prepare_v2(d, "INSERT INTO SONG(PATH,IS_CUE,IS_ISO) VALUES(?1,0,0)", -1, &st, NULL) == SQLITE_OK, "prep song");
    for(int i = 0; i < N; i++){
        snprintf(buf, sizeof buf, "%s/music/artist %d/łĄKA %05d.mp3", g_card, i % 300, i);
        sqlite3_bind_text(st, 1, buf, -1, SQLITE_TRANSIENT); step_done(st);
    }
    sqlite3_finalize(st);
    CHECK(sqlite3_prepare_v2(d, "INSERT INTO DISKOS_RATINGS(PATH,STARS,BASE,PENDING,UPDATED_AT) VALUES(?1,?2,NULL,1,100)", -1, &st, NULL) == SQLITE_OK, "prep rating");
    for(int i = 0; i < PENDING; i++){
        int k = i * (N / PENDING);
        snprintf(buf, sizeof buf, "%s/music/artist %d/łĄKA %05d.mp3", g_card, k % 300, k);
        sqlite3_bind_text(st, 1, buf, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(st, 2, 1 + i % 5);
        step_done(st);
    }
    sqlite3_finalize(st);
    exec_ok(d, "COMMIT"); sqlite3_close(d);

    ed_stats s;
    double t0 = now_s();
    ed_result r = run_sync(&s);
    double dt = now_s() - t0;
    fprintf(stderr, "    20k pass: %.3f s (pulled %d, written %d, engine won %d, unmatched %d)\n",
            dt, s.pulled, s.written, s.engine_won, s.unmatched);
    CHECK(r == ED_OK, "ok");
    CHECK(dt < 1.0, "under 1 s");
    CHECK(s.unmatched == 0, "every row matched across case");
    /* k = i*200 is a multiple of 6 when i is a multiple of 3: those Engine rows are 0 -> written */
    CHECK(s.written == 34 && s.engine_won == 66, "100 pending resolved");
    /* 16,666 Engine rows are rated; 66 of them were pending on the Disc */
    CHECK(s.pulled == 16600, "the rest pulled");
    CASE_DONE();
}

static void c_engine_analysis(void){
    sync_case("s_analysis");
    erow_t er[] = {
        { "../M/a.mp3", "a.mp3", 10, 0 },
        { "../M/b.mp3", "b.mp3", 10, 0 },
        { "../M/c.mp3", "c.mp3", 10, 0 },
        { "../M/d.mp3", "d.mp3", 10, 0 },
        { "../M/e.mp3", "e.mp3", 10, 0 },
    };
    make_engine(3, 0, 3, "u1", er);
    const char *songs[] = { cp("/m/a.mp3"), cp("/M/b.mp3"), cp("/M/c.mp3"), cp("/M/d.mp3") };
    make_disc_norat(songs);
    ed_stats st;
    CHECK(run_sync(&st) == ED_OK && !st.metadata_changed, "missing analysis columns do not break ratings");
    engine_sql("ALTER TABLE Track ADD COLUMN bpm INTEGER; ALTER TABLE Track ADD COLUMN bpmAnalyzed REAL;"
               "ALTER TABLE Track ADD COLUMN key INTEGER; ALTER TABLE Track ADD COLUMN isAnalyzed INTEGER;"
               "UPDATE Track SET bpm=128,bpmAnalyzed=128.25,key=1,isAnalyzed=1 WHERE id=1;"
               "UPDATE Track SET bpm=95,bpmAnalyzed=0,key=99,isAnalyzed=1 WHERE id=2;"
               "UPDATE Track SET key=0,isAnalyzed=0 WHERE id=3;"
               "UPDATE Track SET key=0,isAnalyzed=1 WHERE id=4;"
               "UPDATE Track SET bpm=100,key=6,isAnalyzed=1 WHERE id=5;");
    /* Simulate upgrading a database with an old fingerprint and no analysis marker. */
    disc_sql("DELETE FROM DISKOS_ENGINE_META WHERE K='track_meta_version';");
    snap_t en; snap_engine(&en);
    CHECK(run_sync(&st) == ED_OK && st.metadata_changed && !st.written, "import analysis");
    CHECK(snap_same(&en) && !diskos_dir_exists(), "analysis does not write or back up Engine");
    sqlite3 *d;
    CHECK(sqlite3_open(g_disc, &d) == SQLITE_OK, "open Disc");
    double bpm; int key;
    CHECK(ed_track_meta_get(d, cp("/m/a.mp3"), &bpm, &key) && bpm == 128.25 && key == 1, "precise BPM and folded path");
    CHECK(ed_track_meta_get(d, cp("/M/b.mp3"), &bpm, &key) && bpm == 95 && key == -1, "fallback BPM, invalid key");
    CHECK(!ed_track_meta_get(d, cp("/M/c.mp3"), &bpm, &key) && bpm == 0 && key == -1, "unanalysed key hidden");
    CHECK(ed_track_meta_get(d, cp("/M/d.mp3"), &bpm, &key) && bpm == 0 && key == 0, "valid C major, no BPM");
    CHECK(!ed_track_meta_get(d, cp("/M/e.mp3"), &bpm, &key), "unmatched track not cached");
    CHECK(run_sync(&st) == ED_UNCHANGED && !st.metadata_changed, "unchanged skip");
    /* Force a full pass with identical data; do not mark changed. */
    disc_sql("DELETE FROM DISKOS_ENGINE_META WHERE K='track_meta_version';");
    CHECK(run_sync(&st) == ED_OK && !st.metadata_changed, "identical metadata not rewritten");
    engine_sql("UPDATE Track SET bpmAnalyzed=129.5,key=3 WHERE id=1; DELETE FROM Track WHERE id=4;");
    disc_sql("DELETE FROM DISKOS_ENGINE_META WHERE K='track_meta_version';");
    CHECK(run_sync(&st) == ED_OK && st.metadata_changed, "update and removal");
    CHECK(ed_track_meta_get(d, cp("/m/a.mp3"), &bpm, &key) && bpm == 129.5 && key == 3, "changed metadata");
    CHECK(!ed_track_meta_get(d, cp("/M/d.mp3"), &bpm, &key), "deleted track cache removed");
    char path[600]; engine_path(path, sizeof path, "m.db");
    CHECK(unlink(path) == 0, "remove Engine library");
    CHECK(run_sync(&st) == ED_NO_LIBRARY && st.metadata_changed, "clear cache if no Engine library");
    CHECK(!ed_track_meta_get(d, cp("/m/a.mp3"), &bpm, &key), "absent library cache cleared");
    sqlite3_close(d);
    for(int k = 0; k < 24; k++){
        char expected[8]; snprintf(expected, sizeof expected, "%d%c", (7 + k/2)%12+1, k%2 ? 'A' : 'B');
        CHECK(!strcmp(ed_camelot_key(k), expected), "Camelot mapping");
    }
    CHECK(!ed_camelot_key(-1)[0] && !ed_camelot_key(24)[0], "invalid key");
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
        {"backup_dir_is_file",     c_backup_dir_is_file},
        {"backup_bad_uuid",        c_backup_bad_uuid},
        {"backup_stale_part_removed_first", c_backup_stale_part_removed_first},
        {"backup_datasync_every_16mib", c_backup_datasync_every_16mib},
        {"sync_no_library",        c_sync_no_library},
        {"sync_unknown_schema",    c_sync_unknown_schema},
        {"sync_missing_rating_column", c_sync_missing_rating_column},
        {"sync_first_pull",        c_sync_first_pull},
        {"engine_analysis",        c_engine_analysis},
        {"sync_writes_new_rating", c_sync_writes_new_rating},
        {"sync_mixstream_wins_new", c_sync_mixstream_wins_new},
        {"sync_writes_when_engine_unchanged", c_sync_writes_when_engine_unchanged},
        {"sync_mixstream_wins_changed", c_sync_mixstream_wins_changed},
        {"sync_clear",             c_sync_clear},
        {"sync_skips_null_and_bad_paths", c_sync_skips_null_and_bad_paths},
        {"sync_wildcard_names",    c_sync_wildcard_names},
        {"sync_fallback_unique",   c_sync_fallback_unique},
        {"sync_ambiguous_match_skipped", c_sync_ambiguous_match_skipped},
        {"sync_equal_value_not_written", c_sync_equal_value_not_written},
        {"sync_new_library_keeps_disc", c_sync_new_library_keeps_disc},
        {"sync_new_library_unmatched_stays_pending", c_sync_new_library_unmatched_stays_pending},
        {"sync_unchanged_skips",   c_sync_unchanged_skips},
        {"sync_unchanged_with_stale_pending_skips", c_sync_unchanged_with_stale_pending_skips},
        {"sync_new_song_triggers_pull", c_sync_new_song_triggers_pull},
        {"sync_keeps_change_made_during_pass", c_sync_keeps_change_made_during_pass},
        {"sync_keeps_change_during_pull", c_sync_keeps_change_during_pull},
        {"sync_corrupt_engine_is_error", c_sync_corrupt_engine_is_error},
        {"sync_busy_engine_is_busy", c_sync_busy_engine_is_busy},
        {"sync_busy_disc_is_busy", c_sync_busy_disc_is_busy},
        {"sync_disc_write_locked_writes_nothing", c_sync_disc_write_locked_writes_nothing},
        {"sync_engine_commit_busy_rolls_back_disc", c_sync_engine_commit_busy_rolls_back_disc},
        {"sync_disc_commit_busy_after_engine_commit", c_sync_disc_commit_busy_after_engine_commit},
        {"sync_insert_conflict_keeps_disc_rating", c_sync_insert_conflict_keeps_disc_rating},
        {"sync_abort_writes_nothing", c_sync_abort_writes_nothing},
        {"sync_wal_refused",       c_sync_wal_refused},
        {"sync_hot_journal_rolled_back_first", c_sync_hot_journal_rolled_back_first},
        {"sync_engine_changed_during_pass_is_busy", c_sync_engine_changed_during_pass_is_busy},
        {"sync_backup_refused_writes_nothing", c_sync_backup_refused_writes_nothing},
        {"sync_20k_rows_under_1s", c_sync_20k_rows_under_1s},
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
