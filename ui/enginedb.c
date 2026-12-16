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
    "CREATE TABLE IF NOT EXISTS DISKOS_ENGINE_META(K TEXT PRIMARY KEY, V TEXT NOT NULL);"
    "CREATE TABLE IF NOT EXISTS DISKOS_ENGINE_TRACK_META(PATH TEXT PRIMARY KEY, BPM REAL, MUSICAL_KEY INTEGER);";

const char *ed_camelot_key(int key){
    /* Engine's ordering is the circle of fifths, starting with C / Am. */
    static const char *const keys[] = {
        "8B", "8A", "9B", "9A", "10B", "10A", "11B", "11A", "12B", "12A",
        "1B", "1A", "2B", "2A", "3B", "3A", "4B", "4A", "5B", "5A",
        "6B", "6A", "7B", "7A"
    };
    return key >= 0 && key < 24 ? keys[key] : "";
}

int ed_track_meta_get(sqlite3 *disc, const char *path, double *bpm, int *key){
    *bpm = 0; *key = -1;
    sqlite3_stmt *st;
    if(!disc || !path || sqlite3_prepare_v2(disc,
        "SELECT BPM,MUSICAL_KEY FROM DISKOS_ENGINE_TRACK_META WHERE PATH=?1;", -1, &st, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(st, 1, path, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(st);
    if(rc == SQLITE_ROW){
        *bpm = sqlite3_column_double(st, 0);
        if(sqlite3_column_type(st, 1) != SQLITE_NULL) *key = sqlite3_column_int(st, 1);
    }
    sqlite3_finalize(st);
    return rc == SQLITE_ROW;
}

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
#define ED_BAK_SYNC    (16LL << 20)    /* fdatasync the copy this often */

#ifdef ED_TEST
int64_t ed_test_free_bytes = -1;
int ed_test_abort_after_chunks = -1;
int ed_test_datasync_calls;
int ed_test_datasync_fail_at;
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

static int bak_datasync(int fd){
#ifdef ED_TEST
    if(++ed_test_datasync_calls == ed_test_datasync_fail_at){ errno = EIO; return -1; }
#endif
    return fdatasync(fd);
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
    /* A partial copy left by an earlier run (power cut, crash) must not count against the free space. */
    if(unlink(part) != 0 && errno != ENOENT && errno != ENOTDIR)
        fprintf(stderr, "enginedb: backup: remove stale %s: %s\n", part, strerror(errno));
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

    /* The first copy (hundreds of MB) runs while music plays on a device with little RAM: each chunk read
     * and written is dropped from the page cache (advice only, failures ignored), and the copy is pushed to
     * the card every ED_BAK_SYNC bytes so its pages are clean and can be dropped too. */
    ed_result res = ED_OK;
    int chunks = 0;
    int64_t done = 0, synced = 0;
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
        (void)posix_fadvise(src, (off_t)done, (off_t)n, POSIX_FADV_DONTNEED);
        (void)posix_fadvise(dst, (off_t)done, (off_t)n, POSIX_FADV_DONTNEED);
        done += n;
        chunks++;
        if(done - synced >= ED_BAK_SYNC){
            if(bak_datasync(dst) != 0){ res = bak_fail("fdatasync .part", part); break; }
            (void)posix_fadvise(dst, (off_t)synced, (off_t)(done - synced), POSIX_FADV_DONTNEED);
            synced = done;
        }
    }
    free(buf);
    if(res == ED_OK && done > synced){
        if(bak_datasync(dst) != 0) res = bak_fail("fdatasync .part", part);
        else (void)posix_fadvise(dst, (off_t)synced, (off_t)(done - synced), POSIX_FADV_DONTNEED);
    }
    if(res == ED_OK && fsync(dst) != 0) res = bak_fail("fsync .part", part);
    if(close(dst) != 0 && res == ED_OK) res = bak_fail("close .part", part);
    close(src);
    if(res != ED_OK) return res;
    if(rename(part, bak) != 0) return bak_fail("rename .part", part);
    fsync_dir(dir);
    return ED_OK;
}

/* ---- sync pass ---- */
#ifdef ED_TEST
void (*ed_test_before_disc_commit)(sqlite3 *disc);
#endif

#define ED_BUSY_MS 2000
#define ED_UUID_MAX 128

enum { ACT_NONE = 0, ACT_SYNC, ACT_PULL, ACT_WON, ACT_INSERT };

typedef struct {        /* an Engine Track row whose path resolves onto the card */
    int64_t id, bytes, raw;   /* raw = rating as stored */
    double bpm; int key;      /* 0 BPM / key -1 = absent */
    char *path, *name;        /* resolved card path; file name for the fallback */
    int disc;                 /* index into the Disc rows; -1 unmatched, -2 ambiguous (no fallback) */
    int fb;                   /* matched by the name+size fallback */
    int target;               /* Engine rating to write, -1 = none */
    int fin;                  /* Engine stars once the pass has committed */
    int act;                  /* what the Disc transaction does for this row */
} ed_erow;

typedef struct {        /* a Disc song path (SONG.PATH) with its DISKOS_RATINGS row as read, if any */
    char *path;
    const char *bn;           /* basename, inside path */
    int claims, fbclaims;     /* Engine rows matched by path / by the fallback */
    int has, stars, base, pending;   /* base -1 = NULL */
    int64_t upd;
} ed_drow;

typedef struct { char *path; int stars, base, pending; int64_t upd; } ed_rrow;

typedef struct {
    sqlite3 *disc, *eng;
    ed_erow *er; size_t ne;
    ed_drow *dr; size_t nd;
    ed_drow **byname;
    ed_rrow *rr; size_t nr;
} ed_pass;

static const char *res_name(ed_result r){
    static const char *const n[] = { "ok", "no library", "unchanged", "unsupported", "no space",
                                     "backup failed", "busy", "aborted", "error" };
    return (unsigned)r < sizeof n / sizeof n[0] ? n[r] : "?";
}

/* Log an SQLite failure; BUSY and LOCKED mean "retry later", anything else is an error. */
static ed_result sq_fail(sqlite3 *db, int rc, const char *what){
    fprintf(stderr, "enginedb: sync: %s: %s\n", what, db ? sqlite3_errmsg(db) : sqlite3_errstr(rc));
    rc &= 0xff;
    return rc == SQLITE_BUSY || rc == SQLITE_LOCKED ? ED_BUSY : ED_ERROR;
}

static ed_result oom(void){ fprintf(stderr, "enginedb: sync: out of memory\n"); return ED_ERROR; }

static int grow(void **p, size_t *cap, size_t need, size_t sz){
    if(need <= *cap) return 1;
    size_t nc = *cap ? *cap * 2 : 256;
    while(nc < need) nc *= 2;
    void *q = realloc(*p, nc * sz);
    if(!q) return 0;
    *p = q; *cap = nc;
    return 1;
}

/* 1 if s starts with prefix, folded as in ed_fold_cmp. */
static int fold_prefix(const char *s, const char *prefix){
    const unsigned char *p = (const unsigned char *)s, *q = (const unsigned char *)prefix;
    while(*q){
        if(!*p || fold(dec(&p)) != fold(dec(&q))) return 0;
    }
    return 1;
}

static void fmt_stat(const struct stat *st, char *mt, size_t mcap, char *sz, size_t scap){
    snprintf(mt, mcap, "%lld.%09ld", (long long)st->st_mtim.tv_sec, (long)st->st_mtim.tv_nsec);
    snprintf(sz, scap, "%lld", (long long)st->st_size);
}

static ed_result open_disc(const char *path, sqlite3 **out){
    sqlite3 *d = NULL;
    int rc = sqlite3_open_v2(path, &d, SQLITE_OPEN_READWRITE, NULL);
    if(rc != SQLITE_OK){ ed_result r = sq_fail(d, rc, "open song.db"); sqlite3_close(d); return r; }
    sqlite3_busy_timeout(d, ED_BUSY_MS);
    rc = sqlite3_exec(d, ED_DISC_DDL, 0, 0, 0);
    if(rc != SQLITE_OK){ ed_result r = sq_fail(d, rc, "song.db tables"); sqlite3_close(d); return r; }
    *out = d;
    return ED_OK;
}

typedef struct {
    char uuid[ED_UUID_MAX], mtime[48], size[32], fp[48], last[32];   /* as stored by the last completed pass */
    char fp_now[48];          /* the Disc library fingerprint now: SONG COUNT(*), MAX(ID) */
    int64_t last_at;          /* last_pass_at, valid when last_ok */
    int last_ok, track_meta_ok;
    int fresh;                /* a pending row rated at or after the last pass (or no usable last_pass_at) */
} ed_meta;

static ed_result read_meta(sqlite3 *d, ed_meta *m){
    memset(m, 0, sizeof *m);
    sqlite3_stmt *st;
    int rc = sqlite3_prepare_v2(d, "SELECT K, V FROM DISKOS_ENGINE_META;", -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(d, rc, "read DISKOS_ENGINE_META");
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        const char *k = (const char *)sqlite3_column_text(st, 0), *v = (const char *)sqlite3_column_text(st, 1);
        if(!k || !v) continue;
        if(!strcmp(k, "engine_uuid")) snprintf(m->uuid, sizeof m->uuid, "%s", v);
        else if(!strcmp(k, "engine_mtime")) snprintf(m->mtime, sizeof m->mtime, "%s", v);
        else if(!strcmp(k, "engine_size")) snprintf(m->size, sizeof m->size, "%s", v);
        else if(!strcmp(k, "disc_fingerprint")) snprintf(m->fp, sizeof m->fp, "%s", v);
        else if(!strcmp(k, "track_meta_version")) m->track_meta_ok = !strcmp(v, "1");
        else if(!strcmp(k, "last_pass_at")) snprintf(m->last, sizeof m->last, "%s", v);
    }
    if(rc != SQLITE_DONE){ ed_result r = sq_fail(d, rc, "read DISKOS_ENGINE_META"); sqlite3_finalize(st); return r; }
    sqlite3_finalize(st);
    rc = sqlite3_prepare_v2(d, "SELECT COUNT(*), IFNULL(MAX(ID),0) FROM SONG;", -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(d, rc, "read SONG fingerprint");
    rc = sqlite3_step(st);
    if(rc != SQLITE_ROW){ ed_result r = sq_fail(d, rc, "read SONG fingerprint"); sqlite3_finalize(st); return r; }
    snprintf(m->fp_now, sizeof m->fp_now, "%lld:%lld", (long long)sqlite3_column_int64(st, 0), (long long)sqlite3_column_int64(st, 1));
    sqlite3_finalize(st);
    char *end = NULL;
    errno = 0;
    long long v = strtoll(m->last, &end, 10);
    m->last_ok = m->last[0] && end && !*end && errno == 0;
    m->last_at = v;
    m->fresh = 1;
    if(!m->last_ok) return ED_OK;
    /* >=, not >: a rating made in the second the last pass started may postdate what that pass read */
    rc = sqlite3_prepare_v2(d, "SELECT EXISTS(SELECT 1 FROM DISKOS_RATINGS WHERE PENDING=1 AND UPDATED_AT>=?1);", -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(d, rc, "read DISKOS_RATINGS");
    sqlite3_bind_int64(st, 1, (sqlite3_int64)m->last_at);
    rc = sqlite3_step(st);
    if(rc != SQLITE_ROW){ ed_result r = sq_fail(d, rc, "read DISKOS_RATINGS"); sqlite3_finalize(st); return r; }
    m->fresh = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return ED_OK;
}

/* Before SQLite touches m.db: it must be an SQLite 3 file in rollback-journal mode (header bytes 18 and 19
 * both 1) with no m.db-wal beside it. SQLite opens any existing -wal, even an empty one, runs in WAL mode
 * and checkpoints on close; a WAL-mode file would get a -wal and -shm created. Both are writes we never
 * asked for, so neither case gets as far as sqlite3_open. Plain read(2), no lock held by this process yet. */
static ed_result engine_precheck(const char *dbp, const char *walp){
    struct stat st;
    if(stat(walp, &st) == 0){
        fprintf(stderr, "enginedb: sync refused: %s exists (%lld bytes), write-ahead logs are not supported\n",
                walp, (long long)st.st_size);
        return ED_UNSUPPORTED;
    }
    if(errno != ENOENT){ fprintf(stderr, "enginedb: sync: stat %s: %s\n", walp, strerror(errno)); return ED_ERROR; }
    int fd = open(dbp, O_RDONLY);
    if(fd < 0){ fprintf(stderr, "enginedb: sync: open %s: %s\n", dbp, strerror(errno)); return ED_ERROR; }
    unsigned char h[100];
    ssize_t n = pread(fd, h, sizeof h, 0);
    int err = errno;
    close(fd);
    if(n < 0){ fprintf(stderr, "enginedb: sync: read %s: %s\n", dbp, strerror(err)); return ED_ERROR; }
    if(n < (ssize_t)sizeof h || memcmp(h, "SQLite format 3", 16) != 0){
        fprintf(stderr, "enginedb: sync: %s is not an SQLite 3 database\n", dbp);
        return ED_ERROR;
    }
    if(h[18] != 1 || h[19] != 1){
        fprintf(stderr, "enginedb: sync refused: Engine library is not in rollback-journal mode (header %d/%d)\n", h[18], h[19]);
        return ED_UNSUPPORTED;
    }
    return ED_OK;
}

/* sql is a PRAGMA table_info. 1 when every name in cols is a column, 0 when one is missing (*missing names
 * it), -1 on an SQLite error (*rc holds it). */
int ed_has_cols(sqlite3 *db, const char *sql, const char *const *cols, int n, const char **missing, int *rc){
    sqlite3_stmt *st;
    unsigned seen = 0;
    *rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
    if(*rc != SQLITE_OK) return -1;
    while((*rc = sqlite3_step(st)) == SQLITE_ROW){
        const char *name = (const char *)sqlite3_column_text(st, 1);
        for(int i = 0; name && i < n; i++) if(!sqlite3_stricmp(name, cols[i])) seen |= 1u << i;
    }
    sqlite3_finalize(st);
    if(*rc != SQLITE_DONE) return -1;
    for(int i = 0; i < n; i++) if(!(seen & (1u << i))){ *missing = cols[i]; return 0; }
    return 1;
}

/* The schema gate: Information has exactly one row with a supported version and a usable uuid, and Track
 * has every column the pass reads or writes. */
static ed_result engine_gate(sqlite3 *eng, char *uuid, size_t cap){
    static const char *const icols[] = { "uuid", "schemaVersionMajor", "schemaVersionMinor", "schemaVersionPatch" };
    static const char *const tcols[] = { "id", "path", "filename", "fileBytes", "rating" };
    const char *miss = NULL;
    int rc, h = ed_has_cols(eng, "PRAGMA table_info(Information);", icols, 4, &miss, &rc);
    if(h < 0) return sq_fail(eng, rc, "read Engine Information");
    if(!h){ fprintf(stderr, "enginedb: sync refused: Engine Information has no %s column\n", miss); return ED_UNSUPPORTED; }
    sqlite3_stmt *st;
    rc = sqlite3_prepare_v2(eng, "SELECT uuid, schemaVersionMajor, schemaVersionMinor, schemaVersionPatch FROM Information;", -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(eng, rc, "read Engine Information");
    int rows = 0, maj = -1, min = -1, pat = -1, uuid_ok = 0;
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        if(++rows > 1) continue;
        const char *u = (const char *)sqlite3_column_text(st, 0);
        size_t ul = u ? strlen(u) : 0;
        uuid_ok = ul > 0 && ul < cap && (int)ul == sqlite3_column_bytes(st, 0) && !strchr(u, '/');
        if(uuid_ok) memcpy(uuid, u, ul + 1);
        maj = sqlite3_column_int(st, 1); min = sqlite3_column_int(st, 2); pat = sqlite3_column_int(st, 3);
    }
    if(rc != SQLITE_DONE){ ed_result r = sq_fail(eng, rc, "read Engine Information"); sqlite3_finalize(st); return r; }
    sqlite3_finalize(st);
    if(rows != 1){ fprintf(stderr, "enginedb: sync refused: Engine Information has %d rows\n", rows); return ED_UNSUPPORTED; }
    if(!ed_schema_supported(maj, min, pat)){
        fprintf(stderr, "enginedb: sync refused: Engine schema %d.%d.%d is not supported\n", maj, min, pat);
        return ED_UNSUPPORTED;
    }
    if(!uuid_ok){ fprintf(stderr, "enginedb: sync refused: Engine library uuid missing or unusable\n"); return ED_UNSUPPORTED; }
    h = ed_has_cols(eng, "PRAGMA table_info(Track);", tcols, 5, &miss, &rc);
    if(h < 0) return sq_fail(eng, rc, "read Engine Track columns");
    if(!h){ fprintf(stderr, "enginedb: sync refused: Engine Track has no %s column\n", miss); return ED_UNSUPPORTED; }
    return ED_OK;
}

static int data_version(sqlite3 *db, int64_t *out){
    sqlite3_stmt *st;
    int rc = sqlite3_prepare_v2(db, "PRAGMA data_version;", -1, &st, NULL);
    if(rc != SQLITE_OK) return rc;
    rc = sqlite3_step(st);
    if(rc == SQLITE_ROW){ *out = sqlite3_column_int64(st, 0); rc = SQLITE_OK; }
    sqlite3_finalize(st);
    return rc;
}

/* Track rows whose path resolves onto the card; NULL (streaming) and malformed paths are skipped. */
static ed_result load_engine(ed_pass *p, const char *root){
    sqlite3_stmt *st;
    size_t cap = 0;
    /* Optional analysis columns: older or minimal databases still sync ratings. */
    const char *const cols[] = { "bpmAnalyzed", "bpm", "key", "isAnalyzed" };
    const char *expr[4], *missing = NULL;
    int rc;
    for(int i = 0; i < 4; i++){
        int h = ed_has_cols(p->eng, "PRAGMA table_info(Track);", cols + i, 1, &missing, &rc);
        if(h < 0) return sq_fail(p->eng, rc, "read Engine analysis columns");
        expr[i] = h ? cols[i] : "NULL";
    }
    char sql[256];
    snprintf(sql, sizeof sql, "SELECT id,path,filename,fileBytes,rating,%s,%s,%s,%s FROM Track;",
             expr[0], expr[1], expr[2], expr[3]);
    rc = sqlite3_prepare_v2(p->eng, sql, -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(p->eng, rc, "read Engine Track");
    char buf[ED_PATH_MAX];
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        if(ed_resolve_path((const char *)sqlite3_column_text(st, 1), root, buf, sizeof buf) != 0) continue;
        if(!grow((void **)&p->er, &cap, p->ne + 1, sizeof *p->er)){ sqlite3_finalize(st); return oom(); }
        const char *fn = (const char *)sqlite3_column_text(st, 2);
        if(!fn || !*fn || strchr(fn, '/')) fn = strrchr(buf, '/') + 1;
        ed_erow *e = &p->er[p->ne];
        memset(e, 0, sizeof *e);
        e->path = strdup(buf);
        e->name = strdup(fn);
        if(!e->path || !e->name){ free(e->path); free(e->name); sqlite3_finalize(st); return oom(); }
        e->id = sqlite3_column_int64(st, 0);
        e->bytes = sqlite3_column_int64(st, 3);
        e->raw = sqlite3_column_int64(st, 4);
        e->key = -1;
        double bpm = sqlite3_column_double(st, 5);
        if(!(bpm > 0 && bpm <= 1000)) bpm = sqlite3_column_double(st, 6);
        if(bpm > 0 && bpm <= 1000) e->bpm = bpm;
        /* An explicit not-analysed flag prevents a default zero key becoming C major. */
        if(sqlite3_column_type(st, 8) == SQLITE_NULL || sqlite3_column_int(st, 8)){
            if(sqlite3_column_type(st, 7) == SQLITE_INTEGER){
                int64_t k = sqlite3_column_int64(st, 7);
                if(k >= 0 && k < 24) e->key = (int)k;
            }
        }
        e->disc = -1; e->target = -1;
        p->ne++;
    }
    if(rc != SQLITE_DONE){ ed_result r = sq_fail(p->eng, rc, "read Engine Track"); sqlite3_finalize(st); return r; }
    sqlite3_finalize(st);
    return ED_OK;
}

static int cmp_rrow(const void *a, const void *b){ return strcmp(((const ed_rrow *)a)->path, ((const ed_rrow *)b)->path); }
static int cmp_rkey(const void *k, const void *b){ return strcmp((const char *)k, ((const ed_rrow *)b)->path); }
static int cmp_dpath(const void *a, const void *b){ return ed_fold_cmp(((const ed_drow *)a)->path, ((const ed_drow *)b)->path); }
static int cmp_dname(const void *a, const void *b){ return ed_fold_cmp((*(ed_drow *const *)a)->bn, (*(ed_drow *const *)b)->bn); }

/* DISKOS_RATINGS, then the Disc's own song paths (plain files only, nothing under <card>/Engine Library/),
 * each with its ratings row; sorted by folded path, plus an index by folded basename. */
static ed_result load_disc(ed_pass *p, const char *engine_dir){
    sqlite3_stmt *st;
    size_t cap = 0;
    int rc = sqlite3_prepare_v2(p->disc, "SELECT PATH, STARS, BASE, PENDING, UPDATED_AT FROM DISKOS_RATINGS;", -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(p->disc, rc, "read DISKOS_RATINGS");
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        const char *path = (const char *)sqlite3_column_text(st, 0);
        if(!path) continue;
        if(!grow((void **)&p->rr, &cap, p->nr + 1, sizeof *p->rr)){ sqlite3_finalize(st); return oom(); }
        ed_rrow *r = &p->rr[p->nr];
        if(!(r->path = strdup(path))){ sqlite3_finalize(st); return oom(); }
        r->stars = sqlite3_column_int(st, 1);
        r->base = sqlite3_column_type(st, 2) == SQLITE_NULL ? -1 : sqlite3_column_int(st, 2);
        r->pending = sqlite3_column_int(st, 3);
        r->upd = sqlite3_column_int64(st, 4);
        p->nr++;
    }
    if(rc != SQLITE_DONE){ ed_result r = sq_fail(p->disc, rc, "read DISKOS_RATINGS"); sqlite3_finalize(st); return r; }
    sqlite3_finalize(st);
    if(p->nr) qsort(p->rr, p->nr, sizeof *p->rr, cmp_rrow);

    cap = 0;
    rc = sqlite3_prepare_v2(p->disc, "SELECT DISTINCT PATH FROM SONG WHERE IFNULL(IS_CUE,0)=0 AND IFNULL(IS_ISO,0)=0;", -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(p->disc, rc, "read SONG");
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        const char *path = (const char *)sqlite3_column_text(st, 0);
        if(!path || fold_prefix(path, engine_dir)) continue;
        if(!grow((void **)&p->dr, &cap, p->nd + 1, sizeof *p->dr)){ sqlite3_finalize(st); return oom(); }
        ed_drow *d = &p->dr[p->nd];
        memset(d, 0, sizeof *d);
        if(!(d->path = strdup(path))){ sqlite3_finalize(st); return oom(); }
        const char *sl = strrchr(d->path, '/');
        d->bn = sl ? sl + 1 : d->path;
        d->base = -1;
        const ed_rrow *r = p->nr ? bsearch(d->path, p->rr, p->nr, sizeof *p->rr, cmp_rkey) : NULL;
        if(r){ d->has = 1; d->stars = r->stars; d->base = r->base; d->pending = r->pending; d->upd = r->upd; }
        p->nd++;
    }
    if(rc != SQLITE_DONE){ ed_result r = sq_fail(p->disc, rc, "read SONG"); sqlite3_finalize(st); return r; }
    sqlite3_finalize(st);
    if(!p->nd) return ED_OK;
    qsort(p->dr, p->nd, sizeof *p->dr, cmp_dpath);
    if(!(p->byname = malloc(p->nd * sizeof *p->byname))) return oom();
    for(size_t i = 0; i < p->nd; i++) p->byname[i] = &p->dr[i];
    qsort(p->byname, p->nd, sizeof *p->byname, cmp_dname);
    return ED_OK;
}

static size_t lb_path(const ed_drow *d, size_t n, const char *key){
    size_t lo = 0, hi = n;
    while(lo < hi){ size_t m = lo + (hi - lo) / 2; if(ed_fold_cmp(d[m].path, key) < 0) lo = m + 1; else hi = m; }
    return lo;
}
static size_t lb_name(ed_drow *const *d, size_t n, const char *key){
    size_t lo = 0, hi = n;
    while(lo < hi){ size_t m = lo + (hi - lo) / 2; if(ed_fold_cmp(d[m]->bn, key) < 0) lo = m + 1; else hi = m; }
    return lo;
}

/* Path match by folded comparison; a Disc file claimed by more than one Engine row, or an Engine path
 * equal to several Disc paths, matches nothing. Then the fallback for rows with no path match: same folded
 * file name and stat() size equal to a non-zero fileBytes, among Disc files no path match took, only when
 * exactly one file qualifies and no other row falls back to it. Returns the unmatched count. */
static int match_rows(ed_pass *p){
    for(size_t i = 0; i < p->ne; i++){
        ed_erow *e = &p->er[i];
        size_t lo = lb_path(p->dr, p->nd, e->path), hi = lo;
        while(hi < p->nd && !ed_fold_cmp(p->dr[hi].path, e->path)) hi++;
        if(hi - lo == 1){ e->disc = (int)lo; p->dr[lo].claims++; }
        else if(hi - lo > 1) e->disc = -2;
    }
    for(size_t i = 0; i < p->ne; i++)
        if(p->er[i].disc >= 0 && p->dr[p->er[i].disc].claims > 1) p->er[i].disc = -2;
    for(size_t i = 0; i < p->ne; i++){
        ed_erow *e = &p->er[i];
        if(e->disc != -1 || e->bytes <= 0) continue;
        int cand = -1, nq = 0;
        for(size_t k = lb_name(p->byname, p->nd, e->name); k < p->nd && !ed_fold_cmp(p->byname[k]->bn, e->name); k++){
            ed_drow *d = p->byname[k];
            struct stat st;
            if(d->claims || stat(d->path, &st) != 0 || !S_ISREG(st.st_mode) || (int64_t)st.st_size != e->bytes) continue;
            nq++; cand = (int)(d - p->dr);
        }
        if(nq == 1){ e->disc = cand; e->fb = 1; p->dr[cand].fbclaims++; }
    }
    int unmatched = 0;
    for(size_t i = 0; i < p->ne; i++){
        ed_erow *e = &p->er[i];
        if(e->fb && p->dr[e->disc].fbclaims > 1){ e->disc = -1; e->fb = 0; }
        if(e->disc < 0) unmatched++;
    }
    return unmatched;
}

/* The merge for every matched row (newlib: a different library from the last pass, so every BASE counts as
 * NULL and every rated row as pending). Returns how many Engine rows need writing. */
static size_t decide(ed_pass *p, int newlib){
    size_t nw = 0;
    for(size_t i = 0; i < p->ne; i++){
        ed_erow *e = &p->er[i];
        if(e->disc < 0) continue;
        const ed_drow *d = &p->dr[e->disc];
        int E = ed_stars_from_engine(e->raw < 0 ? 0 : e->raw > 100 ? 100 : (int)e->raw);
        int pend = d->has && (d->pending || (newlib && d->stars > 0));
        int base = d->has && !newlib ? d->base : -1;
        int stars = d->has ? d->stars : 0;
        ed_decision dec = ed_merge(pend, base, stars, E);
        if(dec == ED_WRITE_DISC){
            e->fin = stars;
            int want = ed_engine_from_stars(stars);
            if(want != e->raw){ e->target = want; nw++; }
        } else e->fin = E;
        if(d->has){
            if(newlib || d->pending || d->base != e->fin || d->stars != e->fin)
                e->act = pend && dec == ED_TAKE_ENGINE ? ACT_WON : (!pend && d->stars != e->fin ? ACT_PULL : ACT_SYNC);
        } else if(e->fin > 0) e->act = ACT_INSERT;
    }
    return nw;
}

/* Engine half of the write phase: BEGIN IMMEDIATE on m.db, refused if anyone committed to it since it was
 * read, then the only statement that ever writes to Engine, UPDATE Track SET rating = ? WHERE id = ?, once per
 * target, each changing exactly one row. Leaves the transaction open; on failure the caller rolls it back. */
static ed_result engine_update(ed_pass *p, int64_t dv0, int *n){
    int rc = sqlite3_exec(p->eng, "BEGIN IMMEDIATE;", 0, 0, 0);
    if(rc != SQLITE_OK) return sq_fail(p->eng, rc, "begin Engine write");
    int64_t dv = 0;
    if((rc = data_version(p->eng, &dv)) != SQLITE_OK) return sq_fail(p->eng, rc, "Engine data_version");
    if(dv != dv0){ fprintf(stderr, "enginedb: sync: Engine library changed during the pass, retry later\n"); return ED_BUSY; }
    sqlite3_stmt *st;
    rc = sqlite3_prepare_v2(p->eng, "UPDATE Track SET rating = ? WHERE id = ?", -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(p->eng, rc, "prepare Engine write");
    ed_result r = ED_OK;
    for(size_t i = 0; i < p->ne && r == ED_OK; i++){
        const ed_erow *e = &p->er[i];
        if(e->target < 0) continue;
        sqlite3_bind_int(st, 1, e->target);
        sqlite3_bind_int64(st, 2, e->id);
        rc = sqlite3_step(st);
        if(rc != SQLITE_DONE) r = sq_fail(p->eng, rc, "Engine write");
        else if(sqlite3_changes(p->eng) != 1){
            fprintf(stderr, "enginedb: sync: Engine Track id %lld not updated\n", (long long)e->id);
            r = ED_ERROR;
        } else (*n)++;
        sqlite3_reset(st);
    }
    sqlite3_finalize(st);
    return r;
}

/* Disc half, inside the Disc's write transaction: the new-library reset, then each row's clear, insert or
 * BASE update. A row is cleared only if STARS and UPDATED_AT are still what the pass read, so a rating changed
 * during the pass stays pending; its BASE still records what Engine holds now. */
static ed_result disc_rows(ed_pass *p, const ed_config *cfg, int newlib, int *pulled, int *won, int *changed){
    enum { CLR, BAS, INS, NST };
    static const char *const sql[NST] = {
        "UPDATE DISKOS_RATINGS SET PENDING=0, BASE=?1, STARS=?1 WHERE PATH=?2 AND STARS=?3 AND UPDATED_AT=?4;",
        "UPDATE DISKOS_RATINGS SET BASE=?1 WHERE PATH=?2;",
        "INSERT INTO DISKOS_RATINGS(PATH,STARS,BASE,PENDING,UPDATED_AT) VALUES(?1,?2,?2,0,?3) ON CONFLICT(PATH) DO NOTHING;",
    };
    sqlite3_stmt *st[NST] = { 0 };
    ed_result r = ED_ERROR;
    int rc;
    /* A new library does not know the Disc's unmatched ratings: BASE NULL, rated rows pending until it does. */
    if(newlib && (rc = sqlite3_exec(p->disc, "UPDATE DISKOS_RATINGS SET BASE=NULL, PENDING=CASE WHEN STARS>0 THEN 1 "
                                    "ELSE PENDING END WHERE BASE IS NOT NULL OR (STARS>0 AND PENDING=0);", 0, 0, 0)) != SQLITE_OK){
        r = sq_fail(p->disc, rc, "reset BASE for a new library"); goto out;
    }
    for(int i = 0; i < NST; i++)
        if((rc = sqlite3_prepare_v2(p->disc, sql[i], -1, &st[i], NULL)) != SQLITE_OK){ r = sq_fail(p->disc, rc, "prepare song.db write"); goto out; }
    for(size_t i = 0; i < p->ne; i++){
        const ed_erow *e = &p->er[i];
        if(e->act == ACT_NONE) continue;
        const ed_drow *d = &p->dr[e->disc];
        sqlite3_stmt *s = st[e->act == ACT_INSERT ? INS : CLR];
        if(e->act == ACT_INSERT){
            sqlite3_bind_text(s, 1, d->path, -1, SQLITE_STATIC);
            sqlite3_bind_int(s, 2, e->fin);
            sqlite3_bind_int64(s, 3, (sqlite3_int64)cfg->now);
        } else {
            sqlite3_bind_int(s, 1, e->fin);
            sqlite3_bind_text(s, 2, d->path, -1, SQLITE_STATIC);
            sqlite3_bind_int(s, 3, d->stars);
            sqlite3_bind_int64(s, 4, (sqlite3_int64)d->upd);
        }
        rc = sqlite3_step(s);
        if(rc != SQLITE_DONE){ r = sq_fail(p->disc, rc, "song.db write"); goto out; }
        sqlite3_reset(s);
        if(sqlite3_changes(p->disc) == 1){
            *pulled += e->act == ACT_PULL || e->act == ACT_INSERT;
            *won += e->act == ACT_WON;
            continue;
        }
        /* changed (or inserted) on the Disc during the pass: keep it pending, record Engine's value */
        (*changed)++;
        sqlite3_bind_int(st[BAS], 1, e->fin);
        sqlite3_bind_text(st[BAS], 2, d->path, -1, SQLITE_STATIC);
        rc = sqlite3_step(st[BAS]);
        if(rc != SQLITE_DONE){ r = sq_fail(p->disc, rc, "song.db write"); goto out; }
        sqlite3_reset(st[BAS]);
    }
    r = ED_OK;
out:
    for(int i = 0; i < NST; i++) sqlite3_finalize(st[i]);
    return r;
}

/* Store only unambiguous Engine matches, in the Disc DB. The temporary snapshot
 * makes removals cheap and avoids rewriting unchanged rows on every rating sync. */
static ed_result track_meta_write(ed_pass *p, int *changed){
    int rc = sqlite3_exec(p->disc,
        "CREATE TEMP TABLE ENGINE_TRACK_SNAPSHOT(PATH TEXT PRIMARY KEY,BPM REAL,MUSICAL_KEY INTEGER);",
        0, 0, 0);
    if(rc != SQLITE_OK) return sq_fail(p->disc, rc, "create analysis snapshot");
    sqlite3_stmt *st;
    rc = sqlite3_prepare_v2(p->disc, "INSERT INTO ENGINE_TRACK_SNAPSHOT VALUES(?1,?2,?3);", -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(p->disc, rc, "prepare analysis snapshot");
    for(size_t i = 0; i < p->ne; i++){
        const ed_erow *e = &p->er[i];
        if(e->disc < 0 || (!e->bpm && e->key < 0)) continue;
        sqlite3_bind_text(st, 1, p->dr[e->disc].path, -1, SQLITE_STATIC);
        if(e->bpm) sqlite3_bind_double(st, 2, e->bpm); else sqlite3_bind_null(st, 2);
        if(e->key >= 0) sqlite3_bind_int(st, 3, e->key); else sqlite3_bind_null(st, 3);
        rc = sqlite3_step(st);
        if(rc != SQLITE_DONE){ sqlite3_finalize(st); return sq_fail(p->disc, rc, "fill analysis snapshot"); }
        sqlite3_reset(st);
    }
    sqlite3_finalize(st);
    rc = sqlite3_exec(p->disc,
        "DELETE FROM DISKOS_ENGINE_TRACK_META WHERE PATH NOT IN (SELECT PATH FROM ENGINE_TRACK_SNAPSHOT);",
        0, 0, 0);
    if(rc != SQLITE_OK) return sq_fail(p->disc, rc, "remove stale analysis");
    *changed = sqlite3_changes(p->disc) > 0;
    rc = sqlite3_exec(p->disc,
        "INSERT INTO DISKOS_ENGINE_TRACK_META SELECT * FROM ENGINE_TRACK_SNAPSHOT WHERE 1 "
        "ON CONFLICT(PATH) DO UPDATE SET BPM=excluded.BPM,MUSICAL_KEY=excluded.MUSICAL_KEY "
        "WHERE BPM IS NOT excluded.BPM OR MUSICAL_KEY IS NOT excluded.MUSICAL_KEY;", 0, 0, 0);
    if(rc != SQLITE_OK) return sq_fail(p->disc, rc, "update analysis");
    *changed |= sqlite3_changes(p->disc) > 0;
    return ED_OK;
}

/* Once a library disappears or is found unsupported, never show its old analysis.
 * Invalidate the version marker so reinserting the same library forces a refresh. */
static ed_result track_meta_clear(sqlite3 *d, ed_stats *stats){
    int rc = sqlite3_exec(d, "BEGIN IMMEDIATE;", 0, 0, 0);
    if(rc != SQLITE_OK) return sq_fail(d, rc, "begin analysis clear");
    sqlite3_stmt *st;
    rc = sqlite3_prepare_v2(d, "SELECT EXISTS(SELECT 1 FROM DISKOS_ENGINE_TRACK_META) OR "
        "EXISTS(SELECT 1 FROM DISKOS_ENGINE_META WHERE K='track_meta_version');", -1, &st, NULL);
    if(rc == SQLITE_OK){
        rc = sqlite3_step(st);
        int needed = rc == SQLITE_ROW && sqlite3_column_int(st, 0);
        sqlite3_finalize(st);
        if(rc == SQLITE_ROW && !needed){
            sqlite3_exec(d, "ROLLBACK;", 0, 0, 0);
            return ED_OK;
        }
    }
    if(rc != SQLITE_ROW){
        sqlite3_exec(d, "ROLLBACK;", 0, 0, 0);
        return sq_fail(d, rc, "check stale analysis");
    }
    rc = sqlite3_exec(d, "DELETE FROM DISKOS_ENGINE_TRACK_META;", 0, 0, 0);
    int changed = sqlite3_changes(d) > 0;
    if(rc == SQLITE_OK) rc = sqlite3_exec(d, "DELETE FROM DISKOS_ENGINE_META WHERE K='track_meta_version';COMMIT;", 0, 0, 0);
    if(rc != SQLITE_OK){ sqlite3_exec(d, "ROLLBACK;", 0, 0, 0); return sq_fail(d, rc, "clear analysis"); }
    stats->metadata_changed = changed;
    return ED_OK;
}

/* Upsert n pairs kv[2i] = kv[2i+1] into DISKOS_ENGINE_META. */
static ed_result meta_write(sqlite3 *d, const char *const *kv, int n){
    sqlite3_stmt *st;
    int rc = sqlite3_prepare_v2(d, "INSERT INTO DISKOS_ENGINE_META(K,V) VALUES(?1,?2) ON CONFLICT(K) DO UPDATE SET V=excluded.V;",
                                -1, &st, NULL);
    if(rc != SQLITE_OK) return sq_fail(d, rc, "prepare song.db meta write");
    for(int i = 0; i < n; i++){
        sqlite3_bind_text(st, 1, kv[2 * i], -1, SQLITE_STATIC);
        sqlite3_bind_text(st, 2, kv[2 * i + 1], -1, SQLITE_STATIC);
        rc = sqlite3_step(st);
        if(rc != SQLITE_DONE){ ed_result r = sq_fail(d, rc, "song.db meta write"); sqlite3_finalize(st); return r; }
        sqlite3_reset(st);
    }
    sqlite3_finalize(st);
    return ED_OK;
}

/* The write phase. When Engine needs writing: an abort check, the one-time backup (run with no transaction
 * open: its close(2) of m.db would drop any POSIX lock this process held on the file), another abort check.
 * Then the Disc's BEGIN IMMEDIATE comes first, so a busy song.db (a running scan holds its write lock) stops
 * the pass before Engine is touched; then Engine's transaction and UPDATEs, the Disc rows and the meta that
 * does not depend on m.db's file. Any failure up to here rolls back both sides. Engine COMMIT, then m.db's
 * mtime and size go into the meta and the Disc COMMITs. Only those last Disc steps can fail after Engine has
 * committed; the Disc rows then stay as they were and the next pass settles them on Engine's values. The meta
 * (uuid, m.db mtime/size, the SONG fingerprint fp read before the Disc load, last_pass_at = now) lets the
 * next pass skip when nothing changed; after a change during the pass the fingerprint is stored empty so the
 * next pass cannot skip. */
static ed_result write_pass(ed_pass *p, const ed_config *cfg, int newlib, const char *uuid, const char *dbp,
                            int64_t dv0, size_t nw, const char *fp, ed_stats *stats){
    ed_result r;
    if(nw){
        if(cfg->abort_fn && cfg->abort_fn(cfg->abort_ctx)){
            fprintf(stderr, "enginedb: sync: aborted before the Engine write\n");
            return ED_ABORTED;
        }
        r = ed_backup_ensure(cfg->card_root, uuid, cfg->abort_fn, cfg->abort_ctx);
        if(r != ED_OK){ fprintf(stderr, "enginedb: sync: no Engine write without a backup (%s)\n", res_name(r)); return r; }
        if(cfg->abort_fn && cfg->abort_fn(cfg->abort_ctx)){
            fprintf(stderr, "enginedb: sync: aborted after the backup, before the Engine write\n");
            return ED_ABORTED;
        }
    }
#ifdef ED_TEST
    if(ed_test_before_disc_commit) ed_test_before_disc_commit(p->disc);
#endif
    int rc = sqlite3_exec(p->disc, "BEGIN IMMEDIATE;", 0, 0, 0);
    if(rc != SQLITE_OK) return sq_fail(p->disc, rc, "begin song.db write");
    int n = 0, pulled = 0, won = 0, changed = 0, metadata_changed = 0;
    char now[32], mt[48] = "", sz[32] = "";
    snprintf(now, sizeof now, "%lld", (long long)cfg->now);
    if(nw && (r = engine_update(p, dv0, &n)) != ED_OK) goto fail;
    if((r = disc_rows(p, cfg, newlib, &pulled, &won, &changed)) != ED_OK) goto fail;
    if((r = track_meta_write(p, &metadata_changed)) != ED_OK) goto fail;
    const char *kv[] = { "engine_uuid", uuid, "disc_fingerprint", changed ? "" : fp, "last_pass_at", now,
                         "track_meta_version", "1" };
    if((r = meta_write(p->disc, kv, 4)) != ED_OK) goto fail;
    if(nw){
        rc = sqlite3_exec(p->eng, "COMMIT;", 0, 0, 0);
        if(rc != SQLITE_OK){ r = sq_fail(p->eng, rc, "commit Engine write"); goto fail; }
        stats->written = n;
    }
    sqlite3_close(p->eng);
    p->eng = NULL;
    /* An unknown mtime is stored empty: the next pass then cannot skip. */
    struct stat st;
    if(stat(dbp, &st) == 0) fmt_stat(&st, mt, sizeof mt, sz, sizeof sz);
    else fprintf(stderr, "enginedb: sync: stat %s: %s, the next pass runs in full\n", dbp, strerror(errno));
    const char *kv2[] = { "engine_mtime", mt, "engine_size", sz };
    if((r = meta_write(p->disc, kv2, 2)) != ED_OK) goto fail;
    rc = sqlite3_exec(p->disc, "COMMIT;", 0, 0, 0);
    if(rc != SQLITE_OK){ r = sq_fail(p->disc, rc, "commit song.db write"); goto fail; }
    stats->pulled = pulled;
    stats->engine_won = won;
    stats->metadata_changed = metadata_changed;
    return ED_OK;
fail:
    if(p->eng && !sqlite3_get_autocommit(p->eng)) sqlite3_exec(p->eng, "ROLLBACK;", 0, 0, 0);
    if(!sqlite3_get_autocommit(p->disc)) sqlite3_exec(p->disc, "ROLLBACK;", 0, 0, 0);
    if(stats->written) fprintf(stderr, "enginedb: sync: Engine written, song.db not: the next pass settles on Engine's values\n");
    return r;
}

static ed_result sync_pass(const ed_config *cfg, ed_stats *stats, ed_pass *p){
    if(!cfg || !cfg->card_root || !cfg->disc_db){ fprintf(stderr, "enginedb: sync refused: incomplete config\n"); return ED_ERROR; }
    char dbp[ED_PATH_MAX], walp[ED_PATH_MAX], edir[ED_PATH_MAX];
    if(snprintf(dbp, sizeof dbp, "%s/" ED_DB_DIR "/m.db", cfg->card_root) >= (int)sizeof dbp ||
       snprintf(walp, sizeof walp, "%s-wal", dbp) >= (int)sizeof walp ||
       snprintf(edir, sizeof edir, "%s/Engine Library/", cfg->card_root) >= (int)sizeof edir){
        fprintf(stderr, "enginedb: sync refused: path too long\n");
        return ED_ERROR;
    }
    ed_result r = open_disc(cfg->disc_db, &p->disc);
    if(r != ED_OK) return r;

    struct stat st;
    if(stat(dbp, &st) != 0){
        if(errno == ENOENT || errno == ENOTDIR){ fprintf(stderr, "enginedb: sync: no Engine library at %s\n", dbp); return ED_NO_LIBRARY; }
        fprintf(stderr, "enginedb: sync: stat %s: %s\n", dbp, strerror(errno));
        return ED_ERROR;
    }
    ed_meta m;
    if((r = read_meta(p->disc, &m)) != ED_OK) return r;
    char mt[48], sz[32];
    fmt_stat(&st, mt, sizeof mt, sz, sizeof sz);
    /* Nothing to do when Engine's file, the Disc's song list and the Disc's pending ratings are all as the
     * last completed pass left them. A clock set back since then (now < last_pass_at) never skips. */
    if(!strcmp(m.mtime, mt) && !strcmp(m.size, sz) && !strcmp(m.fp, m.fp_now) &&
       m.track_meta_ok && m.last_ok && cfg->now >= m.last_at && !m.fresh) return ED_UNCHANGED;

    if((r = engine_precheck(dbp, walp)) != ED_OK) return r;
    int rc = sqlite3_open_v2(dbp, &p->eng, SQLITE_OPEN_READWRITE, NULL);
    if(rc != SQLITE_OK) return sq_fail(p->eng, rc, "open Engine library");
    sqlite3_busy_timeout(p->eng, ED_BUSY_MS);
    sqlite3_db_config(p->eng, SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE, 1, (int *)0);
    /* One read transaction: the gate, the data version and Track are one snapshot. The first read rolls
     * back a hot journal, before anything is backed up. */
    if((rc = sqlite3_exec(p->eng, "BEGIN;", 0, 0, 0)) != SQLITE_OK) return sq_fail(p->eng, rc, "begin Engine read");
    char uuid[ED_UUID_MAX];
    if((r = engine_gate(p->eng, uuid, sizeof uuid)) != ED_OK) return r;
    if(stat(walp, &st) == 0){
        fprintf(stderr, "enginedb: sync refused: %s appeared after opening\n", walp);
        return ED_UNSUPPORTED;
    }
    int64_t dv0 = 0;
    if((rc = data_version(p->eng, &dv0)) != SQLITE_OK) return sq_fail(p->eng, rc, "Engine data_version");
    if((r = load_engine(p, cfg->card_root)) != ED_OK) return r;
    if((rc = sqlite3_exec(p->eng, "COMMIT;", 0, 0, 0)) != SQLITE_OK) return sq_fail(p->eng, rc, "end Engine read");

    if((r = load_disc(p, edir)) != ED_OK) return r;
    /* No uuid recorded yet means no earlier library: BASE is only ever written together with it. */
    int newlib = m.uuid[0] && strcmp(m.uuid, uuid) != 0;
    if(newlib) fprintf(stderr, "enginedb: sync: Engine library changed from %s to %s, Disc ratings it lacks stay pending\n", m.uuid, uuid);
    stats->unmatched = match_rows(p);
    size_t nw = decide(p, newlib);
    return write_pass(p, cfg, newlib, uuid, dbp, dv0, nw, m.fp_now, stats);
}

static void close_db(sqlite3 *db){
    if(!db) return;
    if(!sqlite3_get_autocommit(db)) sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
    sqlite3_close(db);
}

ed_result ed_sync(const ed_config *cfg, ed_stats *stats){
    ed_stats local;
    if(!stats) stats = &local;
    memset(stats, 0, sizeof *stats);
    ed_pass p;
    memset(&p, 0, sizeof p);
    ed_result r = sync_pass(cfg, stats, &p);
    if((r == ED_NO_LIBRARY || r == ED_UNSUPPORTED) && p.disc){
        ed_result clear = track_meta_clear(p.disc, stats);
        if(clear != ED_OK) r = clear;
    }
    close_db(p.eng);
    close_db(p.disc);
    for(size_t i = 0; i < p.ne; i++){ free(p.er[i].path); free(p.er[i].name); }
    for(size_t i = 0; i < p.nd; i++) free(p.dr[i].path);
    for(size_t i = 0; i < p.nr; i++) free(p.rr[i].path);
    free(p.er); free(p.dr); free(p.byname); free(p.rr);
    fprintf(stderr, "enginedb: sync %s: pulled %d, written %d, engine won %d, unmatched %d\n",
            res_name(r), stats->pulled, stats->written, stats->engine_won, stats->unmatched);
    return r;
}

/* ---- read-only library snapshot (Engine DJ playlists) ---- */
typedef struct { int64_t id; int idx; } ed_idmap;

struct ed_lib {
    ed_pass p;
    char uuid[ED_UUID_MAX];
    ed_idmap *map; size_t nmap;
};

static int cmp_idmap(const void *a, const void *b){
    int64_t x = ((const ed_idmap *)a)->id, y = ((const ed_idmap *)b)->id;
    return x < y ? -1 : x > y;
}

void ed_lib_close(ed_lib *l){
    if(!l) return;
    ed_pass *p = &l->p;
    close_db(p->eng);
    close_db(p->disc);
    for(size_t i = 0; i < p->ne; i++){ free(p->er[i].path); free(p->er[i].name); }
    for(size_t i = 0; i < p->nd; i++) free(p->dr[i].path);
    for(size_t i = 0; i < p->nr; i++) free(p->rr[i].path);
    free(p->er); free(p->dr); free(p->byname); free(p->rr);
    free(l->map);
    free(l);
}

static ed_result lib_pass(const ed_config *cfg, ed_lib *l){
    ed_pass *p = &l->p;
    if(!cfg || !cfg->card_root || !cfg->disc_db){ fprintf(stderr, "enginedb: library refused: incomplete config\n"); return ED_ERROR; }
    char dbp[ED_PATH_MAX], walp[ED_PATH_MAX], edir[ED_PATH_MAX];
    if(snprintf(dbp, sizeof dbp, "%s/" ED_DB_DIR "/m.db", cfg->card_root) >= (int)sizeof dbp ||
       snprintf(walp, sizeof walp, "%s-wal", dbp) >= (int)sizeof walp ||
       snprintf(edir, sizeof edir, "%s/Engine Library/", cfg->card_root) >= (int)sizeof edir){
        fprintf(stderr, "enginedb: library refused: path too long\n");
        return ED_ERROR;
    }
    ed_result r = open_disc(cfg->disc_db, &p->disc);
    if(r != ED_OK) return r;
    struct stat st;
    if(stat(dbp, &st) != 0){
        if(errno == ENOENT || errno == ENOTDIR){ fprintf(stderr, "enginedb: library: no Engine library at %s\n", dbp); return ED_NO_LIBRARY; }
        fprintf(stderr, "enginedb: library: stat %s: %s\n", dbp, strerror(errno));
        return ED_ERROR;
    }
    if((r = engine_precheck(dbp, walp)) != ED_OK) return r;
    int rc = sqlite3_open_v2(dbp, &p->eng, SQLITE_OPEN_READONLY, NULL);
    if(rc != SQLITE_OK) return sq_fail(p->eng, rc, "open Engine library read-only");
    sqlite3_busy_timeout(p->eng, ED_BUSY_MS);
    /* A hot journal cannot be rolled back through a read-only connection: the first read fails. */
    if((rc = sqlite3_exec(p->eng, "BEGIN;", 0, 0, 0)) != SQLITE_OK) return sq_fail(p->eng, rc, "begin Engine read");
    if((r = engine_gate(p->eng, l->uuid, sizeof l->uuid)) != ED_OK) return r;
    if(stat(walp, &st) == 0){
        fprintf(stderr, "enginedb: library refused: %s appeared after opening\n", walp);
        return ED_UNSUPPORTED;
    }
    if((r = load_engine(p, cfg->card_root)) != ED_OK) return r;
    if((r = load_disc(p, edir)) != ED_OK) return r;
    match_rows(p);
    size_t n = 0;
    for(size_t i = 0; i < p->ne; i++) if(p->er[i].disc >= 0) n++;
    if(n){
        if(!(l->map = malloc(n * sizeof *l->map))) return oom();
        for(size_t i = 0; i < p->ne; i++)
            if(p->er[i].disc >= 0){ l->map[l->nmap].id = p->er[i].id; l->map[l->nmap].idx = p->er[i].disc; l->nmap++; }
        qsort(l->map, l->nmap, sizeof *l->map, cmp_idmap);
    }
    return ED_OK;
}

ed_result ed_lib_open(const ed_config *cfg, ed_lib **out){
    if(!out) return ED_ERROR;
    *out = NULL;
    ed_lib *l = calloc(1, sizeof *l);
    if(!l) return oom();
    ed_result r = lib_pass(cfg, l);
    if(r != ED_OK){ ed_lib_close(l); return r; }
    *out = l;
    return ED_OK;
}

ed_result ed_engine_open_write(const ed_config *cfg, const char *expected_uuid, sqlite3 **out){
    if(!out) return ED_ERROR;
    *out = NULL;
    if(!cfg || !cfg->card_root || !expected_uuid || !expected_uuid[0]) return ED_ERROR;
    char dbp[ED_PATH_MAX], walp[ED_PATH_MAX];
    if(snprintf(dbp, sizeof dbp, "%s/" ED_DB_DIR "/m.db", cfg->card_root) >= (int)sizeof dbp ||
       snprintf(walp, sizeof walp, "%s-wal", dbp) >= (int)sizeof walp) return ED_ERROR;
    struct stat fs;
    if(stat(dbp, &fs) != 0) return (errno == ENOENT || errno == ENOTDIR) ? ED_NO_LIBRARY : ED_ERROR;
    ed_result r = engine_precheck(dbp, walp);
    if(r != ED_OK) return r;
    sqlite3 *d = NULL;
    int rc = sqlite3_open_v2(dbp, &d, SQLITE_OPEN_READWRITE, NULL);
    if(rc != SQLITE_OK){ r = sq_fail(d, rc, "open Engine library for playlist write"); sqlite3_close(d); return r; }
    sqlite3_busy_timeout(d, ED_BUSY_MS);
    char uuid[ED_UUID_MAX];
    if((r = engine_gate(d, uuid, sizeof uuid)) != ED_OK){ sqlite3_close(d); return r; }
    if(strcmp(uuid, expected_uuid)){
        fprintf(stderr, "enginedb: playlist write refused: Engine library changed\n");
        sqlite3_close(d); return ED_BUSY;
    }
    if(stat(walp, &fs) == 0){
        fprintf(stderr, "enginedb: playlist write refused: %s appeared after opening\n", walp);
        sqlite3_close(d); return ED_UNSUPPORTED;
    }
    if(errno != ENOENT){ sqlite3_close(d); return ED_ERROR; }
    sqlite3_exec(d, "PRAGMA foreign_keys=ON;", 0, 0, 0);
    *out = d;
    return ED_OK;
}

sqlite3 *ed_lib_engine(const ed_lib *l){ return l ? l->p.eng : NULL; }
sqlite3 *ed_lib_disc(const ed_lib *l){ return l ? l->p.disc : NULL; }
const char *ed_lib_uuid(const ed_lib *l){ return l ? l->uuid : NULL; }

const char *ed_lib_disc_path(const ed_lib *l, int64_t track_id){
    if(!l || !l->nmap) return NULL;
    ed_idmap key = { track_id, 0 };
    const ed_idmap *m = bsearch(&key, l->map, l->nmap, sizeof *l->map, cmp_idmap);
    return m ? l->p.dr[m->idx].path : NULL;
}

ed_result ed_stamp_now(const ed_config *cfg, sqlite3 *disc, char *out, size_t cap){
    if(!cfg || !cfg->card_root || !disc || !out || cap == 0) return ED_ERROR;
    char dbp[ED_PATH_MAX];
    if(snprintf(dbp, sizeof dbp, "%s/" ED_DB_DIR "/m.db", cfg->card_root) >= (int)sizeof dbp){
        fprintf(stderr, "enginedb: stamp refused: path too long\n");
        return ED_ERROR;
    }
    struct stat st;
    if(stat(dbp, &st) != 0){
        if(errno == ENOENT || errno == ENOTDIR) return ED_NO_LIBRARY;
        fprintf(stderr, "enginedb: stamp: stat %s: %s\n", dbp, strerror(errno));
        return ED_ERROR;
    }
    char mt[48], sz[32];
    fmt_stat(&st, mt, sizeof mt, sz, sizeof sz);
    sqlite3_stmt *s;
    int rc = sqlite3_prepare_v2(disc, "SELECT COUNT(*), IFNULL(MAX(ID),0) FROM SONG;", -1, &s, NULL);
    if(rc != SQLITE_OK) return sq_fail(disc, rc, "read SONG fingerprint");
    rc = sqlite3_step(s);
    if(rc != SQLITE_ROW){ ed_result r = sq_fail(disc, rc, "read SONG fingerprint"); sqlite3_finalize(s); return r; }
    long long cnt = sqlite3_column_int64(s, 0), mx = sqlite3_column_int64(s, 1);
    sqlite3_finalize(s);
    if(snprintf(out, cap, "%s|%s|%lld:%lld", mt, sz, cnt, mx) >= (int)cap){ out[0] = 0; return ED_ERROR; }
    return ED_OK;
}
