/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Engine DJ library access: pure logic (see enginedb.h). */
#include "enginedb.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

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

/* ---- one-time backup ---- */
#define ED_DB_DIR      "Engine Library/Database2"
#define ED_BAK_CHUNK   (1 << 20)
#define ED_BAK_MARGIN  (16LL << 20)

#ifdef ED_TEST
int64_t ed_test_free_bytes = -1;
int ed_test_abort_after_chunks = -1;
#endif

static int64_t free_bytes(const char *root){
#ifdef ED_TEST
    if(ed_test_free_bytes >= 0) return ed_test_free_bytes;
#endif
    struct statvfs v;
    if(statvfs(root, &v) != 0){ fprintf(stderr, "enginedb: backup: statvfs %s: %s\n", root, strerror(errno)); return -1; }
    return (int64_t)v.f_bavail * (int64_t)v.f_frsize;
}

static void fsync_dir(const char *dir){
    int fd = open(dir, O_RDONLY | O_DIRECTORY);
    if(fd < 0){ fprintf(stderr, "enginedb: backup: open dir %s: %s\n", dir, strerror(errno)); return; }
    if(fsync(fd) != 0) fprintf(stderr, "enginedb: backup: fsync dir %s: %s\n", dir, strerror(errno));
    close(fd);
}

static ed_result bak_fail(const char *what, const char *part){
    fprintf(stderr, "enginedb: backup failed: %s: %s\n", what, strerror(errno));
    if(part) unlink(part);
    return ED_BACKUP_FAILED;
}

ed_result ed_backup_ensure(const char *card_root, const char *uuid, ed_abort_fn abort_fn, void *ctx){
    if(!card_root || !uuid || !*uuid || strchr(uuid, '/')){
        fprintf(stderr, "enginedb: backup refused: %s\n", !card_root ? "no card root" : "bad uuid");
        return ED_ERROR;
    }
    char dbp[ED_PATH_MAX], dir[ED_PATH_MAX], bak[ED_PATH_MAX], part[ED_PATH_MAX];
    if(snprintf(dbp, sizeof dbp, "%s/" ED_DB_DIR "/m.db", card_root) >= (int)sizeof dbp ||
       snprintf(dir, sizeof dir, "%s/" ED_DB_DIR "/diskOS", card_root) >= (int)sizeof dir ||
       snprintf(bak, sizeof bak, "%s/m.db.%s.bak", dir, uuid) >= (int)sizeof bak ||
       snprintf(part, sizeof part, "%s.part", bak) >= (int)sizeof part){
        fprintf(stderr, "enginedb: backup refused: path too long\n");
        return ED_ERROR;
    }
    struct stat st;
    if(stat(bak, &st) == 0) return ED_OK;
    int src = open(dbp, O_RDONLY);
    if(src < 0){
        if(errno == ENOENT){ fprintf(stderr, "enginedb: backup: no Engine library at %s\n", dbp); return ED_NO_LIBRARY; }
        return bak_fail("open m.db", NULL);
    }
    if(fstat(src, &st) != 0){ ed_result r = bak_fail("stat m.db", NULL); close(src); return r; }
    int64_t fb = free_bytes(card_root);
    if(fb < 0){ close(src); return ED_BACKUP_FAILED; }
    if(fb < (int64_t)st.st_size + ED_BAK_MARGIN){
        fprintf(stderr, "enginedb: backup refused: not enough free space (%lld free, need %lld)\n",
                (long long)fb, (long long)st.st_size + ED_BAK_MARGIN);
        close(src); return ED_NO_SPACE;
    }
    if(mkdir(dir, 0777) != 0 && errno != EEXIST){ ed_result r = bak_fail("mkdir diskOS", NULL); close(src); return r; }
    int dst = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if(dst < 0){ ed_result r = bak_fail("create .part", NULL); close(src); return r; }
    char *buf = malloc(ED_BAK_CHUNK);
    if(!buf){ errno = ENOMEM; ed_result r = bak_fail("alloc buffer", part); close(dst); close(src); return r; }

    ed_result res = ED_OK;
    int chunks = 0;
    for(;;){
        int stop = abort_fn && abort_fn(ctx);
#ifdef ED_TEST
        if(ed_test_abort_after_chunks >= 0 && chunks >= ed_test_abort_after_chunks) stop = 1;
#endif
        if(stop){
            fprintf(stderr, "enginedb: backup aborted after %d chunk(s), partial copy removed\n", chunks);
            unlink(part); res = ED_ABORTED; break;
        }
        ssize_t n = read(src, buf, ED_BAK_CHUNK);
        if(n < 0 && errno == EINTR) continue;
        if(n < 0){ res = bak_fail("read m.db", part); break; }
        if(n == 0) break;
        for(ssize_t off = 0; off < n; ){
            ssize_t w = write(dst, buf + off, (size_t)(n - off));
            if(w < 0 && errno == EINTR) continue;
            if(w <= 0){ if(w == 0) errno = EIO; res = bak_fail("write .part", part); break; }
            off += w;
        }
        if(res != ED_OK) break;
        chunks++;
    }
    free(buf);
    if(res == ED_OK && fsync(dst) != 0) res = bak_fail("fsync .part", part);
    if(close(dst) != 0 && res == ED_OK) res = bak_fail("close .part", part);
    close(src);
    if(res != ED_OK) return res;
    if(rename(part, bak) != 0) return bak_fail("rename .part", part);
    fsync_dir(dir);
    return ED_OK;
}
