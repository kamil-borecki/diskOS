# Star Ratings Shared with Engine DJ Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rate the playing track 0–5 stars on the Disc and keep those ratings in step with the Engine DJ library on the Disc's own SD card.

**Architecture:** A host-testable C module `ui/enginedb.c` owns everything about Engine: path folding and resolution, the schema gate, the merge rule, the one-time backup and the sync pass. It works on plain SQLite handles and paths, never on LVGL or diskOS globals. `ui/ratings.c` is the glue: a worker thread that runs the pass under the SD leases, plus UI-thread calls for reading and setting a rating. `ui/stars.c` draws stars and `ui/npmenus.c` adds the Rating row and picker.

**Tech Stack:** C (gnu11), LVGL 9.2.2, vendored SQLite 3.46.1 (`ui/sqlite3.c`), host tests in `ui/tests` (gcc, ASan/UBSan), device build via the Docker builder in `ui/Dockerfile`.

**Spec:** `docs/superpowers/specs/2026-12-14-star-ratings-engine-design.md`

## Global Constraints

- New files start with `/* SPDX-License-Identifier: GPL-3.0-or-later */` and `/* Copyright (C) 2026 diskOS contributors */`.
- No hard-coded colours or fonts in UI code: theme roles only (`TC(...)`, `TF(...)`); `make -C ui check-theme` must pass.
- No en/em dash, ellipsis or curly quotes in new or changed app sources (the `checkpunct` rule). Check only our files: upstream font files already fail it.
- UI strings are English and go through `tr()`.
- Card I/O never runs on the UI thread. Every card access happens between `sd_io_begin()`/`sd_io_end()` and every card write also between `sd_write_begin()`/`sd_write_end()` (`ui/main.c:1212`, `ui/sdio.h`).
- Engine database: never change its schema or `journal_mode`. The only statement that writes to it is `UPDATE Track SET rating = ? WHERE id = ?`.
- Schema gate accepts exactly 3.0.0, 3.0.1, 3.0.2, 3.0.3. `Track` must have `id`, `path`, `filename`, `fileBytes`, `rating`.
- Stars 0..5 ↔ Engine `rating` 0, 20, 40, 60, 80, 100. Unrated is `0`.
- Engine `path` `../X` resolves to `/tmp/sdcard/X`. Engine DB: `/tmp/sdcard/Engine Library/Database2/m.db`. Backup: `/tmp/sdcard/Engine Library/Database2/diskOS/m.db.<uuid>.bak`.
- Every refusal and failure is logged to stderr with the prefix `enginedb: ` and a reason.
- Kamil's real `m.db` never enters the repo; fixtures are built in the tests.
- Commit messages cite `file:line` for the behaviour they change.
- **Spec correction:** the spec puts the library uuid in `DISKOS_META`, but `DISKOS_META.V` is `INTEGER NOT NULL` (`ui/musicdb.c:120`). Use a new table `DISKOS_ENGINE_META(K TEXT PRIMARY KEY, V TEXT NOT NULL)` with keys `engine_uuid`, `engine_mtime`, `engine_size`.

## Review Focus

1. A rating changed on the Disc while a pass is running must stay pending, not be marked as synced by that pass. Test: `sync_keeps_change_made_during_pass` (Task 4).
2. The card is exported or the Disc shuts down during the 341 MB backup copy. The partial copy must be removed and the Engine file left alone, with a retry later. Test: `backup_abort_removes_part` (Task 3).
3. A corrupt or locked Engine file, or a busy `song.db`, must cause no writes on either side and a retry later, with no toast spam. Tests: `sync_corrupt_engine_is_error`, `sync_busy_engine_is_busy` (Task 4).
4. Not enough free space for the backup must cause no write to Engine, one toast per card session, and a retry when space appears. Tests: `backup_no_space` (Task 3), `ratings_toast_once_per_card` device check (Task 7).
5. A library the size of Kamil's (~15k tracks) must not stall: a pass over 20,000 Engine rows and 20,000 Disc songs must finish in under 1 s on the host. Test: `sync_20k_rows_under_1s` (Task 4).

---

### Task 1: Engine pure logic (folding, paths, gate, merge)

**Files:**
- Create: `ui/enginedb.h`, `ui/enginedb.c`
- Create: `ui/tests/enginedb_test.c`
- Modify: `ui/tests/Makefile` (target `enginedb_test`, added to `run`; compile `../sqlite3.c` once into `sqlite3_host.o` without sanitizers, link it in)

**Interfaces:**
- Produces (in `ui/enginedb.h`):
  - `#define ED_CARD_ROOT "/tmp/sdcard"`, `#define ED_PATH_MAX 1024`
  - `int ed_fold_cmp(const char *a, const char *b);` returns <0, 0, >0 after simple case folding of U+0041–U+005A, U+00C0–U+00DE except U+00D7, and U+0100–U+017F (Unicode simple folding). Every other code point, and invalid UTF-8, compares byte for byte.
  - `int ed_resolve_path(const char *engine_path, const char *card_root, char *out, size_t cap);` returns 0 and writes `card_root "/" X` for `engine_path == "../X"`. Returns -1 for NULL, empty, absolute, no leading `../`, a second `../`, any `/./`, `/../` or `//`, or output longer than `cap`.
  - `int ed_schema_supported(int major, int minor, int patch);`
  - `int ed_stars_from_engine(int rating);` (`(rating + 10) / 20` clamped to 0..5) and `int ed_engine_from_stars(int stars);`
  - `typedef enum { ED_TAKE_ENGINE = 0, ED_WRITE_DISC = 1 } ed_decision;`
  - `ed_decision ed_merge(int pending, int base, int disc_stars, int engine_stars);` where `base == -1` means NULL. Rule (spec step 7): not pending → take Engine; pending and base NULL → write Disc only if `engine_stars == 0`; pending and `engine_stars == base` → write Disc; otherwise take Engine.

- [ ] **Step 1: Write the failing tests** in `ui/tests/enginedb_test.c`, in the `CHECK`/`CASE_DONE` style of `ui/tests/config_test.c`:

```c
CHECK(ed_fold_cmp("/tmp/sdcard/MUZYKA/a.mp3", "/tmp/sdcard/muzyka/A.MP3") == 0, "ascii fold");
CHECK(ed_fold_cmp("ŁĄKA/Źdźbło.flac", "łąka/źdźbło.FLAC") == 0, "polish fold");
CHECK(ed_fold_cmp("ÀÉÎÕÜ", "àéîõü") == 0, "latin-1 fold");
CHECK(ed_fold_cmp("×", "÷") != 0, "U+00D7 not folded");
CHECK(ed_fold_cmp("ЖУК", "жук") != 0, "cyrillic not folded");
CHECK(ed_fold_cmp("a", "b") < 0 && ed_fold_cmp("b", "a") > 0, "ordering");
char o[ED_PATH_MAX];
CHECK(ed_resolve_path("../MUZYKA/x y/a.mp3", "/tmp/sdcard", o, sizeof o) == 0 && !strcmp(o, "/tmp/sdcard/MUZYKA/x y/a.mp3"), "resolve");
CHECK(ed_resolve_path(NULL, "/tmp/sdcard", o, sizeof o) == -1, "null (Beatport row)");
CHECK(ed_resolve_path("/abs/a.mp3", "/tmp/sdcard", o, sizeof o) == -1, "absolute");
CHECK(ed_resolve_path("MUZYKA/a.mp3", "/tmp/sdcard", o, sizeof o) == -1, "no ../");
CHECK(ed_resolve_path("../../a.mp3", "/tmp/sdcard", o, sizeof o) == -1, "escapes card");
CHECK(ed_resolve_path("../A/../b.mp3", "/tmp/sdcard", o, sizeof o) == -1, "inner ..");
CHECK(ed_resolve_path("../A//b.mp3", "/tmp/sdcard", o, sizeof o) == -1, "double slash");
CHECK(ed_resolve_path("../a.mp3", "/tmp/sdcard", o, 8) == -1, "too long");
CHECK(ed_schema_supported(3,0,3) && ed_schema_supported(3,0,0), "known");
CHECK(!ed_schema_supported(3,0,4) && !ed_schema_supported(3,1,0) && !ed_schema_supported(2,20,3), "unknown refused");
CHECK(ed_stars_from_engine(0)==0 && ed_stars_from_engine(20)==1 && ed_stars_from_engine(100)==5 && ed_stars_from_engine(250)==5 && ed_stars_from_engine(-5)==0, "stars");
CHECK(ed_engine_from_stars(3)==60, "engine value");
CHECK(ed_merge(0, 4, 2, 5) == ED_TAKE_ENGINE, "not pending");
CHECK(ed_merge(1, -1, 3, 0) == ED_WRITE_DISC, "new, engine unrated");
CHECK(ed_merge(1, -1, 3, 4) == ED_TAKE_ENGINE, "new, rated on Mixstream");
CHECK(ed_merge(1, 5, 2, 5) == ED_WRITE_DISC, "engine unchanged");
CHECK(ed_merge(1, 5, 2, 3) == ED_TAKE_ENGINE, "engine changed since");
CHECK(ed_merge(1, 5, 0, 5) == ED_WRITE_DISC, "clear");
```

- [ ] **Step 2: Run to verify it fails**

Run: `make -C ui/tests enginedb_test`
Expected: build fails, `enginedb.h` not found.

- [ ] **Step 3: Implement the functions above** in `ui/enginedb.c`. `ed_fold_cmp` decodes UTF-8 one code point at a time and folds through a small table. Latin Extended-A is not a uniform even→odd pattern: pin U+0130/U+0131, U+0138, U+0139–U+0148 (odd→even), U+0149, U+0178→U+00FF, U+0179–U+017E (odd→even) and U+017F as in Unicode CaseFolding.txt (simple folding).

- [ ] **Step 4: Run the tests**

Run: `make -C ui/tests enginedb_test && ./ui/tests/enginedb_test`
Expected: all enginedb cases pass, with no ASan/UBSan reports.

- [ ] **Step 5: Commit**

```bash
git add ui/enginedb.h ui/enginedb.c ui/tests/enginedb_test.c ui/tests/Makefile
git commit -m "enginedb: path folding, resolution, schema gate and merge rule"
```

### Task 2: Disc-side ratings table and get/set

**Files:**
- Modify: `ui/enginedb.h`, `ui/enginedb.c`
- Modify: `ui/musicdb.c` (run the DDL in `db()` next to `PLAY_STATS`, `ui/musicdb.c:104`), `ui/musicdb.h`
- Test: `ui/tests/enginedb_test.c`

**Interfaces:**
- Consumes: none from Task 1.
- Produces:
  - `extern const char ED_DISC_DDL[];` creates `DISKOS_RATINGS(PATH TEXT PRIMARY KEY, STARS INTEGER NOT NULL, BASE INTEGER, PENDING INTEGER NOT NULL DEFAULT 0, UPDATED_AT INTEGER NOT NULL)` and `DISKOS_ENGINE_META(K TEXT PRIMARY KEY, V TEXT NOT NULL)`, both `IF NOT EXISTS`.
  - `int ed_rating_get(sqlite3 *disc, const char *path);` returns 0..5, 0 when there is no row, -1 on error.
  - `int ed_rating_set(sqlite3 *disc, const char *path, int stars, int64_t now);` upserts `STARS`, sets `PENDING = 1` and `UPDATED_AT = now`. `BASE` is NULL on insert and unchanged on update. Returns 1 on success, 0 on error or `stars` outside 0..5.
  - `int mdb_rating_get(const char *path);` and `int mdb_rating_set(const char *path, int stars);` in `ui/musicdb.c`: thin wrappers on `db()` with `time(NULL)`.

- [ ] **Step 1: Write the failing tests**: `disc_set_get_roundtrip` (set 4 → get 4; a row with `PENDING=1`, `BASE IS NULL`), `disc_set_keeps_base` (insert a row with `BASE=5`, set 2 → `BASE` still 5, `STARS` 2, `PENDING` 1), `disc_set_rejects_6`, `disc_get_missing_is_0`, `disc_ddl_idempotent` (`ED_DISC_DDL` run twice → OK).
- [ ] **Step 2: Run to verify they fail** (`make -C ui/tests run`: undefined `ed_rating_set`).
- [ ] **Step 3: Implement** `ED_DISC_DDL`, `ed_rating_get`, `ed_rating_set` (`INSERT ... ON CONFLICT(PATH) DO UPDATE`) and the musicdb wrappers. In `db()`, treat a BUSY/LOCKED result of the DDL like the existing schema steps (`busy |=`).
- [ ] **Step 4: Run** `make -C ui/tests run` (all enginedb cases pass) and the host syntax check of `ui/musicdb.c` (the gcc `-fsyntax-only` line in Task 7 Step 1). Expected: no errors.
- [ ] **Step 5: Commit** `enginedb, musicdb: DISKOS_RATINGS table with get/set`.

### Task 3: One-time Engine backup

**Files:**
- Modify: `ui/enginedb.h`, `ui/enginedb.c`
- Test: `ui/tests/enginedb_test.c`

**Interfaces:**
- Produces:
  - `typedef enum { ED_OK = 0, ED_NO_LIBRARY, ED_UNCHANGED, ED_UNSUPPORTED, ED_NO_SPACE, ED_BACKUP_FAILED, ED_BUSY, ED_ABORTED, ED_ERROR } ed_result;`
  - `typedef int (*ed_abort_fn)(void *ctx);` returns non-zero to stop.
  - `ed_result ed_backup_ensure(const char *card_root, const char *uuid, ed_abort_fn abort_fn, void *ctx);`
  - Test seam under `#ifdef ED_TEST`: `extern int64_t ed_test_free_bytes;` (-1 = use `statvfs`) and `extern int ed_test_abort_after_chunks;` (-1 = off).
- Behaviour:
  - Returns ED_OK at once when `<card>/Engine Library/Database2/diskOS/m.db.<uuid>.bak` exists.
  - Otherwise it needs free space ≥ the size of `m.db` + 16 MiB (else ED_NO_SPACE).
  - It creates the `diskOS` folder and copies `m.db` to `.bak.part` in 1 MiB chunks, checking `abort_fn` before each chunk (stop → remove `.part`, ED_ABORTED).
  - Then it `fsync`s, renames to `.bak` and `fsync`s the folder.
  - Any I/O error removes `.part` and returns ED_BACKUP_FAILED.
  - It never opens `m.db` for writing.

- [ ] **Step 1: Write the failing tests**:
  - `backup_copies_exact_bytes` (3 MiB random `m.db` → `.bak` identical, no `.part`);
  - `backup_exists_is_noop` (`.bak` mtime unchanged on second call);
  - `backup_no_space` (`ed_test_free_bytes = size`, so short of the 16 MiB margin → ED_NO_SPACE, no `diskOS` files);
  - `backup_abort_removes_part` (`ed_test_abort_after_chunks = 1` → ED_ABORTED, neither `.part` nor `.bak`, `m.db` bytes unchanged);
  - `backup_missing_db` (no `m.db` → ED_NO_LIBRARY).
  
  Each test uses a fresh temp card dir under `/tmp/diskos_edtest/<case>`.
- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement `ed_backup_ensure`.**
- [ ] **Step 4: Run** `make -C ui/tests run`. Expected: all pass.
- [ ] **Step 5: Commit** `enginedb: fail-closed one-time backup of the Engine library`.

### Task 4: The sync pass

**Files:**
- Modify: `ui/enginedb.h`, `ui/enginedb.c`
- Test: `ui/tests/enginedb_test.c` (fixture helpers `make_engine()` and `make_disc()` described below)

**Interfaces:**
- Consumes: everything from Tasks 1–3.
- Produces:
  - `typedef struct { const char *card_root; const char *disc_db; ed_abort_fn abort_fn; void *abort_ctx; int64_t now; } ed_config;`
  - `typedef struct { int pulled, written, engine_won, unmatched; } ed_stats;`
  - `ed_result ed_sync(const ed_config *cfg, ed_stats *stats);`
  - Test seam under `#ifdef ED_TEST`: `extern void (*ed_test_before_disc_commit)(sqlite3 *disc);`
- Behaviour (spec steps 2–9, with these decisions pinned):
  1. Open `disc_db` with its own connection and `busy_timeout` 2000 ms, then run `ED_DISC_DDL`. BUSY → ED_BUSY.
  2. Missing `m.db` → ED_NO_LIBRARY. If the `stat()` mtime and size equal `engine_mtime`/`engine_size` in meta and no row has `PENDING=1` → ED_UNCHANGED, without opening Engine.
  3. Open Engine read-write, `busy_timeout` 2000 ms; a hot `m.db-journal` is rolled back by SQLite on the first read. Read `Information` and `PRAGMA table_info(Track)`; check the gate (ED_UNSUPPORTED). Garbage file or other SQLite error → ED_ERROR; BUSY/LOCKED → ED_BUSY.
  4. If `engine_uuid` in meta differs from `Information.uuid`, treat every `BASE` as NULL and every row with `STARS > 0` as pending for this pass.
  5. Load `SELECT id, path, filename, fileBytes, rating FROM Track` and `SELECT DISTINCT PATH FROM SONG WHERE IFNULL(IS_CUE,0)=0 AND IFNULL(IS_ISO,0)=0`. Drop Disc paths under `<card>/Engine Library/`. Match by `ed_fold_cmp` on the resolved path, using sort plus binary search, not an O(n²) scan and not SQL `LIKE`.
  6. Fallback for an Engine row with no path match: `ed_fold_cmp` on the basename, and `stat()` size equal to a non-zero `fileBytes`, only when exactly one Disc path qualifies. Count other unmatched rows in `stats.unmatched`.
  7. Decide each matched row with `ed_merge`. Before the first Engine write, `ed_backup_ensure` must return ED_OK; otherwise return its result and write nothing.
  8. Engine writes: one `BEGIN IMMEDIATE` … `COMMIT` with `UPDATE Track SET rating=? WHERE id=?` only where the value changes.
  9. Disc writes: one transaction. Pulls insert or update `STARS = BASE = E` (insert only when E > 0). Synced or Engine-won rows are cleared with `UPDATE ... SET PENDING=0, BASE=?, STARS=? WHERE PATH=? AND STARS=<value read> AND UPDATED_AT=<value read>`, so a change made during the pass stays pending. Then store `engine_uuid`, `engine_mtime` and `engine_size` from a `stat()` after the Engine commit.

- [ ] **Step 1: Write the fixture helpers and failing tests.**
  - `make_engine(dir, maj, min, pat, uuid, rows)`: `Information(id, uuid, schemaVersionMajor, schemaVersionMinor, schemaVersionPatch)`; `Track(id INTEGER PRIMARY KEY AUTOINCREMENT, path TEXT UNIQUE, filename TEXT, fileBytes INTEGER, rating INTEGER, lastEditTime INTEGER)`; the trigger `CREATE TRIGGER t AFTER UPDATE OF rating ON Track BEGIN UPDATE Track SET lastEditTime=strftime('%s') WHERE ROWID=NEW.ROWID; END;`.
  - `make_disc(path, songs, ratings)`: `SONG(ID INTEGER PRIMARY KEY, PATH TEXT, IS_CUE INT, IS_ISO INT)` plus `ED_DISC_DDL` rows.
  - Cases (Engine paths relative, Disc paths under the temp card root):
    - `sync_no_library` → ED_NO_LIBRARY, Disc unchanged.
    - `sync_unknown_schema` (3.1.0) → ED_UNSUPPORTED; Engine file bytes unchanged.
    - `sync_missing_rating_column` → ED_UNSUPPORTED.
    - `sync_first_pull`: Engine `../MUZYKA/a.mp3` = 100; Disc song `<card>/muzyka/a.mp3`; result: Disc row STARS 5, BASE 5, PENDING 0; `pulled == 1`; Engine unchanged; no `.bak` written.
    - `sync_writes_new_rating`: Disc pending STARS 3 BASE NULL; Engine 0 → Engine 60, `lastEditTime` not NULL, Disc PENDING 0, BASE 3, `.bak` exists and equals the pre-pass file.
    - `sync_mixstream_wins_new`: Disc pending 3, BASE NULL; Engine 80 → Disc STARS 4; Engine 80; `engine_won == 1`.
    - `sync_writes_when_engine_unchanged`: Disc pending 2, BASE 5; Engine 100 → Engine 40.
    - `sync_mixstream_wins_changed`: Disc pending 2, BASE 5; Engine 60 → Disc 3.
    - `sync_clear`: Disc pending 0, BASE 5; Engine 100 → Engine 0.
    - `sync_skips_null_and_bad_paths`: rows with NULL, `../../x` and an absolute path are ignored. A Disc song under `<card>/Engine Library/Music/` is never matched.
    - `sync_wildcard_names`: files named `100%_mix.mp3` and `a_b.mp3` match only themselves.
    - `sync_fallback_unique`: Engine `../OLD/x.mp3`, fileBytes 1234; Disc `<card>/NEW/X.MP3`, a real 1234-byte file → matched. With a second 1234-byte `X.MP3` in another folder → unmatched.
    - `sync_new_library_keeps_disc`: meta uuid A, Disc STARS 4 BASE 4 not pending; Engine uuid B rating 0 → Engine 80. A second fixture with Engine B rating 20 → Disc 1.
    - `sync_unchanged_skips`: second pass with no changes → ED_UNCHANGED; Engine mtime unchanged.
    - `sync_keeps_change_made_during_pass`: `ed_test_before_disc_commit` sets that row to STARS 1, UPDATED_AT+1 → after the pass the row is PENDING 1, STARS 1.
    - `sync_corrupt_engine_is_error`: `m.db` is 4 KiB of random bytes → ED_ERROR; Disc rows unchanged.
    - `sync_busy_engine_is_busy`: another connection holds `BEGIN EXCLUSIVE` → ED_BUSY within 3 s; Disc unchanged.
    - `sync_20k_rows_under_1s`: 20,000 Engine rows and 20,000 Disc songs, mixed case, 100 pending → ED_OK in < 1.0 s wall time (`clock_gettime(CLOCK_MONOTONIC)`).
- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement `ed_sync`.** It logs one `enginedb: ` line per pass with the result and stats.
- [ ] **Step 4: Run** `make -C ui/tests run`. Expected: all enginedb cases pass, no sanitizer reports. `failed_persist_retry` in `config_test` fails when run as root; that is a known environment limit, not a regression.
- [ ] **Step 5: Commit** `enginedb: two-way sync pass with Engine on the card`.

### Task 5: Worker and triggers

**Files:**
- Create: `ui/ratings.h`, `ui/ratings.c`
- Modify: `ui/main.c` (init, triggers, UI poll), `ui/Makefile` (`APP_SRCS` += `$(APP)/enginedb.c $(APP)/ratings.c`)

**Interfaces:**
- Consumes: `ed_sync`, `ed_config`, `ed_result`, `mdb_rating_get`, `mdb_rating_set`, `sd_io_begin/end`, `sd_write_begin/end`, `sd_io_allowed`, `sd_io_media_generation`.
- Produces:
  - `void ratings_init(void);` starts the detached worker once.
  - `void ratings_request_sync(void);` is thread-safe and coalesces requests.
  - `void ratings_poll_ui(void);` runs on the UI thread and shows a pending toast.
  - `int ratings_get(const char *path);` → `mdb_rating_get`.
  - `int ratings_set(const char *path, int stars);` → `mdb_rating_set`, then `ratings_request_sync()`; returns 1 on success.
- Behaviour:
  - The worker waits on a condition variable, waits 2 s after the last request and runs one pass.
  - It skips the pass (until the next request) if `sd_io_begin()` or `sd_write_begin()` refuses.
  - It passes `abort_fn = !sd_io_allowed()`, `disc_db = "/usr/data/fiio/db/song.db"`, `card_root = ED_CARD_ROOT` and `now = time(NULL)`.
  - On ED_UNSUPPORTED or ED_NO_SPACE it posts one toast per card, keyed by `sd_io_media_generation()`:
    - `"Engine library not supported - ratings kept on the Disc"`
    - `"No space for the Engine backup - ratings kept on the Disc"`
  - Other results are logged only.
- Triggers:
  - `ratings_init()` after the existing startup init in `main.c`.
  - `ratings_request_sync()` in `library_poll_changes()` right after `g_library_reload = g_library_check = 0;` (`ui/main.c:2016`): a card return and a wake both pass through there.
  - Also from `ratings_set`.
  - `ratings_poll_ui()` at the end of `scanner_poll()` (`ui/main.c:2019`).

- [ ] **Step 1: Implement `ui/ratings.c` and the hooks.** This is glue over tested code, so it gets no host test. Its behaviour is checked on the device in Task 7.
- [ ] **Step 2: Host syntax check** of `ui/ratings.c` and `ui/main.c` (the command in Task 7 Step 1). Expected: no errors.
- [ ] **Step 3: Commit** `ratings: background sync worker and triggers`.

### Task 6: Stars widget, Rating row and picker

**Files:**
- Create: `ui/stars.h`, `ui/stars.c`
- Modify: `ui/npmenus.c`, `ui/Makefile` (`APP_SRCS` += `$(APP)/stars.c`)

**Interfaces:**
- Consumes: `ratings_get`, `ratings_set`, `ui_dialog_create/finalize/button` (`ui/ui_dialog.h`), `track_state_t.is_cue`, `is_cue_valid`, `is_sacd`, `ui_receiver_active()`.
- Produces:
  - `lv_obj_t *stars_create(lv_obj_t *parent, int32_t star_px, int total);` draws `total` five-point stars in a row with `lv_draw_triangle` in `LV_EVENT_DRAW_MAIN`. Filled stars use `TC(ACCENT_PRIMARY)`; empty ones use a `TC(TEXT_MUTED)` outline.
  - `void stars_set(lv_obj_t *stars, int filled);`
- Behaviour:
  - `npmenu_create` adds a row `"Rating"` directly under the Favourites row (`ui/npmenus.c:152`) with `stars_create(row, 16, 5)` aligned right.
  - `npmenu_set` re-reads `ratings_get(g_path)` only when `g_path` changed.
  - The row is dimmed with the Favourites pattern, and a tap only toasts when:
    - nothing is playing: `"No song to rate"`;
    - `ui_receiver_active()`: `"Return to Local first"`;
    - a CUE or SACD/ISO track: `"Rating is not available for CUE and ISO tracks"`.
  - Otherwise a tap opens a `ui_dialog` (scrim, width 300) with five 48×48 buttons, each holding `stars_create(btn, 32, 1)`; button i shows filled if i < current.
  - Tapping star N sets `N == current ? 0 : N`, closes the dialog and refreshes the row. It toasts `"Rated 1 star"` / `"Rated %d stars"` / `"Rating cleared"`, or `"Couldn't save the rating"` on failure.
  - Close the dialog in `npmenu_close_transients()`.

- [ ] **Step 1: Implement the widget, the row and the picker.**
- [ ] **Step 2: Checks**: the host syntax check of `ui/stars.c` and `ui/npmenus.c`; `make -C ui check-theme`; `LC_ALL=C.UTF-8 grep -nP '[\x{2013}\x{2014}\x{2018}\x{2019}\x{201C}\x{201D}\x{2026}]' ui/stars.c ui/stars.h ui/ratings.c ui/ratings.h ui/enginedb.c ui/enginedb.h ui/npmenus.c`. Expected: no errors, check-theme silent, the grep finds nothing.
- [ ] **Step 3: Commit** `npmenus: Rating row and star picker`.

### Task 7: Docs, real-library check, device build and test

**Files:**
- Modify: `docs/TOUR.md` (a "Ratings and Engine DJ" part under Now Playing), `CHANGELOG.md` (Unreleased entry)

- [ ] **Step 1: Host syntax check of every changed UI file.** Run from `ui/`:
  `for f in enginedb.c ratings.c stars.c npmenus.c musicdb.c main.c; do gcc -fsyntax-only -std=gnu11 -D_GNU_SOURCE -DLV_CONF_INCLUDE_SIMPLE -I. -I.. -Ithird_party/freetype-2.13.3/include -Ithird_party/harfbuzz-14.6.0/src -Ithird_party/mbedtls-3.6.7/include -Ithird_party/mbedconfig -DMBEDTLS_CONFIG_FILE='"airplay_mbedtls_config.h"' -Ithird_party/nanopb-0.4.9.1 -Ithird_party/cast $f || exit 1; done`
  Expected: exit 0.
- [ ] **Step 2: Write the docs.** Say plainly: ratings live in Engine's database on the card; only tracks the Mixstream has loaded get stars in Engine; the first change makes a one-time backup of about the size of `m.db`; an unknown Engine version pauses syncing.
- [ ] **Step 3: Real-library check.** Run `ed_sync` against a **copy** of Kamil's `m.db` (read-only folder `~/Desktop/engine-db` on his Mac). Do it in the device workspace (`device_bash`), building a small harness there if gcc is available; otherwise ask Kamil before moving the file anywhere. Use a Disc fixture whose songs are the Engine paths with the folder name's case flipped.
  - Expected: ED_OK; `pulled == 483` (every rated row has a path); `unmatched == 0`; the 54 Beatport rows skipped.
  - After setting one pending rating and a second pass, compare all columns of `Track`, `PerformanceData` and `Playlist*` with the original copy. Exactly one `Track` row differs, and only in `rating` and `lastEditTime`.
- [ ] **Step 4: Commit** the docs: `docs: ratings and Engine DJ`. Push the branch `star-ratings`.
- [ ] **Step 5 (Kamil, on the Mac): device build.** `cd ui && docker build -t diskos-ui-builder . && docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" diskos-ui-builder`. Expected: `ui/mq_ui` is produced.
- [ ] **Step 6 (Kamil): deploy and check** with `docs/DEV_WORKFLOW.md` (Debug Mode, SSH, hot-reload). Before the first rating, copy the card's `Engine Library` folder to the Mac. Checklist:
  1. After start, songs rated on the Mixstream show their stars in Options › Rating.
  2. Rate a song → toast. About 2 s later the first backup starts. For a ~341 MB library it takes a while: note how long, from the first `m.db.<uuid>.bak.part` to `/tmp/sdcard/Engine Library/Database2/diskOS/m.db.<uuid>.bak`. The log (`/usr/data/diskos_boot.log` when relaunched as in `docs/DEV_WORKFLOW.md`) then shows `enginedb: sync ok: pulled N, written 1, engine won N, unmatched N`.
  3. USB Storage → Mixstream → the song shows the new stars.
  4. Change a rating on the Mixstream → back to the Disc → the Disc shows it.
  5. Start USB Storage during the first backup → the export is not blocked for more than a few seconds; no `.part` is left; the backup completes later.
  6. The toast `ratings_toast_once_per_card`: with the card nearly full, the space toast appears once, not on every wake.
  7. A CUE track and AirPlay Receiving show the dimmed row with the right toast.
  8. Keep a FLAC playing while the first backup runs (item 2) and listen for dropouts.
  9. Start Library Rescan while a pass runs (easiest during the first backup, so the scan is still running when the pass reaches its write step). Expect `enginedb: sync: begin song.db write: database is locked` and `enginedb: sync busy: pulled 0, written 0, ...` in the log, no change to `m.db` (same mtime and size), and a `sync ok` pass after the scan finishes.
  10. Rate several times quickly while a pass commits. Each rating either saves (its toast) or shows "Couldn't save the rating"; the Rating row never shows a value you did not set, and after the next pass Engine holds the last saved one.
