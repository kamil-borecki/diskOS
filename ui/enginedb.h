/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Engine DJ library access for star ratings. This part is pure logic (no LVGL, no diskOS globals):
 * path folding and resolution, the schema gate and the merge rule. */
#ifndef ENGINEDB_H
#define ENGINEDB_H

#include <stddef.h>
#include <stdint.h>
#include "sqlite3.h"

#define ED_CARD_ROOT "/tmp/sdcard"
#define ED_PATH_MAX  1024

/* Compare two UTF-8 strings after simple case folding of U+0041-U+005A, U+00C0-U+00DE (not U+00D7)
 * and U+0100-U+017F (Unicode CaseFolding.txt simple mappings). Everything else, and invalid UTF-8,
 * compares byte for byte. Returns <0, 0, >0. */
int ed_fold_cmp(const char *a, const char *b);

/* Engine path "../X" -> card_root "/" X. 0 on success, -1 for NULL, empty, absolute, missing leading
 * "../", a second "../", any "/./", "/../" or "//", or when the result does not fit in cap. */
int ed_resolve_path(const char *engine_path, const char *card_root, char *out, size_t cap);

/* Engine schemaVersion gate: exactly 3.0.0 .. 3.0.3. */
int ed_schema_supported(int major, int minor, int patch);

/* Engine rating 0,20,..,100 <-> stars 0..5. Both clamp. */
int ed_stars_from_engine(int rating);
int ed_engine_from_stars(int stars);

typedef enum { ED_TAKE_ENGINE = 0, ED_WRITE_DISC = 1 } ed_decision;

/* Merge rule for one track. base == -1 means NULL (never synced). */
ed_decision ed_merge(int pending, int base, int disc_stars, int engine_stars);

/* Disc side (song.db): DISKOS_RATINGS holds the rating per song path (BASE is the Engine rating, in
 * stars, last seen in sync; NULL = never synced; PENDING = changed on the Disc, not yet written to
 * Engine). DISKOS_ENGINE_META holds the Engine library identity (engine_uuid, engine_mtime,
 * engine_size). DISKOS_ENGINE_TRACK_META caches read-only analysis. One string with CREATE TABLE IF NOT EXISTS statements, for sqlite3_exec. */
extern const char ED_DISC_DDL[];

/* Stars 0..5 for path; 0 when there is no row; -1 on error. */
int ed_rating_get(sqlite3 *disc, const char *path);

/* Cached analysis: missing BPM=0, missing key=-1. Returns 1 for a matching cached row. */
int ed_track_meta_get(sqlite3 *disc, const char *path, double *bpm, int *key);
const char *ed_camelot_key(int key);  /* empty string for invalid key */

/* Upsert STARS, set PENDING=1 and UPDATED_AT=now; BASE is NULL on insert, unchanged on update.
 * 1 on success, 0 on error or stars outside 0..5. */
int ed_rating_set(sqlite3 *disc, const char *path, int stars, int64_t now);

/* Outcome of the Engine-facing operations (backup here, the sync pass in later tasks). */
typedef enum {
    ED_OK = 0, ED_NO_LIBRARY, ED_UNCHANGED, ED_UNSUPPORTED, ED_NO_SPACE,
    ED_BACKUP_FAILED, ED_BUSY, ED_ABORTED, ED_ERROR
} ed_result;

/* Returns non-zero to stop a long operation (card exported, shutdown). */
typedef int (*ed_abort_fn)(void *ctx);

/* One-time, fail-closed copy of <card_root>/Engine Library/Database2/m.db to
 * Database2/diskOS/m.db.<uuid>.bak. ED_OK at once if that backup exists. A .bak.part left by an earlier
 * run is removed first; then it needs free space of at least size(m.db) + 16 MiB (else ED_NO_SPACE).
 * Copies to .bak.part in 1 MiB chunks, checking abort_fn (may be NULL) before each chunk; abort -> .part
 * removed, ED_ABORTED. Each chunk is dropped from the page cache on both files, and the copy is
 * fdatasync'd every 16 MiB and at the end, then fsync'd. Any I/O or sync error removes .part and gives
 * ED_BACKUP_FAILED. A bad uuid ("" or with '/') is ED_ERROR. No m.db -> ED_NO_LIBRARY. Never opens m.db
 * for writing. */
ed_result ed_backup_ensure(const char *card_root, const char *uuid, ed_abort_fn abort_fn, void *ctx);

/* One sync pass between the Disc (disc_db = song.db) and the Engine library on the card. */
typedef struct {
    const char *card_root;   /* ED_CARD_ROOT on the device */
    const char *disc_db;     /* song.db path; must exist */
    ed_abort_fn abort_fn;    /* may be NULL; when Engine needs writing, checked before and after the backup, and by the copy */
    void *abort_ctx;
    int64_t now;             /* unix time: rows inserted by a pull, and last_pass_at */
} ed_config;

typedef struct {
    int pulled;      /* not-pending Disc rows whose STARS were inserted or changed from Engine */
    int written;     /* Engine Track rows updated */
    int engine_won;  /* pending Disc rows resolved by taking Engine's value */
    int metadata_changed; /* cached BPM/key changed; refresh Now Playing */
    int unmatched;   /* Engine rows with a resolvable path and no Disc match */
} ed_stats;

/* The pass (spec steps 2-9). ED_UNCHANGED, without opening Engine, when m.db's mtime and size, the SONG
 * fingerprint (COUNT(*), MAX(ID)) and the pending ratings are as the last completed pass left them (meta
 * keys engine_mtime, engine_size, disc_fingerprint, last_pass_at). Fails closed: the rollback-journal check,
 * the schema gate and the one-time backup all run before the only Engine write, UPDATE Track SET rating=?
 * WHERE id=?. The song.db write lock is taken before Engine's, and Engine commits just before song.db.
 * m.db can be written in only two ways:
 *  - by SQLite itself, at the pass's first read of m.db, if it finds a hot journal (m.db-journal left by a
 *    writer that stopped mid-transaction): it rolls m.db back to its last committed state and deletes the
 *    journal. That happens before the gate, so also in a pass that is then refused, and before the backup;
 *  - by the UPDATE, which is committed only in an ED_OK pass, or in a pass whose Engine COMMIT succeeded and
 *    whose last song.db steps (two meta writes, COMMIT) then failed: ED_BUSY or ED_ERROR with
 *    stats->written > 0 and a log line. The Disc rows stay as they were, still pending, and the next pass
 *    settles them on the values Engine now holds; a rating changed on the Disc before that next pass is
 *    then replaced by Engine's value.
 * Every other refusal or error leaves m.db as it was. Logs one "enginedb: " summary line per pass, plus one
 * line per refusal or failure. stats may be NULL. */
ed_result ed_sync(const ed_config *cfg, ed_stats *stats);

/* sql is a PRAGMA table_info. 1 when every name in cols is a column, 0 when one is missing (*missing names
 * it), -1 on an SQLite error (*rc holds it). */
int ed_has_cols(sqlite3 *db, const char *sql, const char *const *cols, int n, const char **missing, int *rc);

/* Read-only snapshot of the Engine library next to the Disc's song list, for Engine playlists. Same
 * refusals as ed_sync (m.db-wal, journal mode, schema gate), then Track is matched to Disc paths exactly
 * as the ratings pass matches it. m.db is opened SQLITE_OPEN_READONLY; nothing is ever written to it, and
 * a hot journal fails the open (ED_ERROR). On ED_OK a read transaction on m.db stays open until
 * ed_lib_close, so Engine reads through ed_lib_engine see one snapshot. cfg->now is not used. */
typedef struct ed_lib ed_lib;
ed_result ed_lib_open(const ed_config *cfg, ed_lib **out);   /* *out is NULL unless ED_OK */
sqlite3 *ed_lib_engine(const ed_lib *l);
sqlite3 *ed_lib_disc(const ed_lib *l);
const char *ed_lib_uuid(const ed_lib *l);
/* The Disc path the Engine track id matched, or NULL (unmatched, ambiguous, or unknown id). */
const char *ed_lib_disc_path(const ed_lib *l, int64_t track_id);
void ed_lib_close(ed_lib *l);                                 /* NULL is fine; ends the read transaction */
/* Reopen the already-validated library for a bounded playlist write. Repeats WAL/header/schema/uuid gates. */
ed_result ed_engine_open_write(const ed_config *cfg, const char *expected_uuid, sqlite3 **out);

/* "<mtime>|<size>|<COUNT(*)>:<MAX(ID)>": m.db's mtime and size (fmt_stat format) and the SONG fingerprint
 * ed_sync keeps. ED_NO_LIBRARY when m.db is absent. cap is at least 128. */
ed_result ed_stamp_now(const ed_config *cfg, sqlite3 *disc, char *out, size_t cap);

#ifdef ED_TEST
/* Host-test seams, built only with -DED_TEST. */
extern int64_t ed_test_free_bytes;       /* -1 = use statvfs */
extern int ed_test_abort_after_chunks;   /* -1 = off; N = abort once N chunks have been copied */
extern int ed_test_datasync_calls;       /* fdatasync calls made by the backup copy */
extern int ed_test_datasync_fail_at;     /* 0 = off; N = the Nth fdatasync call fails with EIO */
/* Called after the reads and the backup, just before the write transactions begin (song.db's, then
 * Engine's): a change made here is a change made during the pass. */
extern void (*ed_test_before_disc_commit)(sqlite3 *disc);
#endif

#endif
