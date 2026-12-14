/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Engine DJ library access: pure logic (see enginedb.h). */
#include "enginedb.h"
#include <string.h>
#include <stdio.h>

/* Decode one code point at *s. Invalid or truncated sequences (including overlongs, surrogates and
 * values above U+10FFFF) yield 0x110000 + the first byte and consume one byte, so they never equal
 * a valid code point. */
static uint32_t dec(const unsigned char **sp){
    const unsigned char *s = *sp;
    unsigned c = s[0];
    if(c < 0x80){ *sp = s + 1; return c; }
    int n; uint32_t cp, min;
    if(c >= 0xC2 && c <= 0xDF){ n = 1; cp = c & 0x1F; min = 0x80; }
    else if((c & 0xF0) == 0xE0){ n = 2; cp = c & 0x0F; min = 0x800; }
    else if(c >= 0xF0 && c <= 0xF4){ n = 3; cp = c & 0x07; min = 0x10000; }
    else { *sp = s + 1; return 0x110000u + c; }
    for(int i = 1; i <= n; i++){
        if((s[i] & 0xC0) != 0x80){ *sp = s + 1; return 0x110000u + c; }
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    if(cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)){ *sp = s + 1; return 0x110000u + c; }
    *sp = s + n + 1;
    return cp;
}

static uint32_t fold(uint32_t c){
    if(c < 0x80) return (c >= 'A' && c <= 'Z') ? c + 32 : c;
    if(c >= 0xC0 && c <= 0xDE) return c == 0xD7 ? c : c + 32;
    if(c < 0x100 || c > 0x17F) return c;
    if(c == 0x130 || c == 0x131 || c == 0x138 || c == 0x149) return c;   /* no simple fold */
    if(c == 0x178) return 0xFF;
    if(c == 0x17F) return 's';
    if(c >= 0x139 && c <= 0x148) return (c & 1) ? c + 1 : c;             /* odd -> even */
    if(c >= 0x179 && c <= 0x17E) return (c & 1) ? c + 1 : c;             /* odd -> even */
    return (c & 1) ? c : c + 1;                                          /* even -> odd */
}

int ed_fold_cmp(const char *a, const char *b){
    const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
    for(;;){
        uint32_t x = *p ? fold(dec(&p)) : 0, y = *q ? fold(dec(&q)) : 0;
        if(x != y) return x < y ? -1 : 1;
        if(!x) return 0;
    }
}

int ed_resolve_path(const char *engine_path, const char *card_root, char *out, size_t cap){
    if(!engine_path || !card_root || !out || !cap) return -1;
    if(strncmp(engine_path, "../", 3) != 0) return -1;
    const char *x = engine_path + 3;
    if(!*x) return -1;
    /* No segment may be empty, "." or "..": covers "//", "/./", "/../" and a second leading "../". */
    for(const char *seg = x; ; ){
        const char *e = strchr(seg, '/');
        size_t n = e ? (size_t)(e - seg) : strlen(seg);
        if(n == 0 || (n == 1 && seg[0] == '.') || (n == 2 && seg[0] == '.' && seg[1] == '.')) return -1;
        if(!e) break;
        seg = e + 1;
    }
    size_t rl = strlen(card_root), xl = strlen(x);
    if(rl + 1 + xl + 1 > cap) return -1;
    memcpy(out, card_root, rl);
    out[rl] = '/';
    memcpy(out + rl + 1, x, xl + 1);
    return 0;
}

int ed_schema_supported(int major, int minor, int patch){
    return major == 3 && minor == 0 && patch >= 0 && patch <= 3;
}

int ed_stars_from_engine(int rating){
    int s = (rating + 10) / 20;
    if(rating < 0) return 0;
    return s > 5 ? 5 : s;
}

int ed_engine_from_stars(int stars){
    if(stars < 0) stars = 0;
    if(stars > 5) stars = 5;
    return stars * 20;
}

ed_decision ed_merge(int pending, int base, int disc_stars, int engine_stars){
    (void)disc_stars;
    if(!pending) return ED_TAKE_ENGINE;
    if(base == -1) return engine_stars == 0 ? ED_WRITE_DISC : ED_TAKE_ENGINE;
    return engine_stars == base ? ED_WRITE_DISC : ED_TAKE_ENGINE;
}

const char ED_DISC_DDL[] =
    "CREATE TABLE IF NOT EXISTS DISKOS_RATINGS(PATH TEXT PRIMARY KEY, STARS INTEGER NOT NULL, "
    "BASE INTEGER, PENDING INTEGER NOT NULL DEFAULT 0, UPDATED_AT INTEGER NOT NULL);"
    "CREATE TABLE IF NOT EXISTS DISKOS_ENGINE_META(K TEXT PRIMARY KEY, V TEXT NOT NULL);";

int ed_rating_get(sqlite3 *disc, const char *path){
    if(!disc || !path){ fprintf(stderr, "enginedb: rating_get: %s\n", !disc ? "no database" : "no path"); return -1; }
    sqlite3_stmt *st;
    if(sqlite3_prepare_v2(disc, "SELECT STARS FROM DISKOS_RATINGS WHERE PATH=?1;", -1, &st, NULL) != SQLITE_OK){
        fprintf(stderr, "enginedb: rating_get prepare: %s\n", sqlite3_errmsg(disc)); return -1;
    }
    sqlite3_bind_text(st, 1, path, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st), stars = -1;
    if(rc == SQLITE_ROW) stars = sqlite3_column_int(st, 0);
    else if(rc == SQLITE_DONE) stars = 0;
    else fprintf(stderr, "enginedb: rating_get step: %s\n", sqlite3_errmsg(disc));
    sqlite3_finalize(st);
    return stars;
}

int ed_rating_set(sqlite3 *disc, const char *path, int stars, int64_t now){
    if(!disc || !path || stars < 0 || stars > 5){
        fprintf(stderr, "enginedb: rating_set refused: %s\n", !disc ? "no database" : !path ? "no path" : "stars out of range");
        return 0;
    }
    sqlite3_stmt *st;
    if(sqlite3_prepare_v2(disc,
        "INSERT INTO DISKOS_RATINGS(PATH,STARS,BASE,PENDING,UPDATED_AT) VALUES(?1,?2,NULL,1,?3) "
        "ON CONFLICT(PATH) DO UPDATE SET STARS=?2, PENDING=1, UPDATED_AT=?3;", -1, &st, NULL) != SQLITE_OK){
        fprintf(stderr, "enginedb: rating_set prepare: %s\n", sqlite3_errmsg(disc)); return 0;
    }
    sqlite3_bind_text(st, 1, path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 2, stars);
    sqlite3_bind_int64(st, 3, (sqlite3_int64)now);
    int rc = sqlite3_step(st);
    if(rc != SQLITE_DONE) fprintf(stderr, "enginedb: rating_set step: %s\n", sqlite3_errmsg(disc));
    sqlite3_finalize(st);
    return rc == SQLITE_DONE;
}
