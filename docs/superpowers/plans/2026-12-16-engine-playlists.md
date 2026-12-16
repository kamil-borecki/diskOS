# Engine DJ playlists on the Disc: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every Engine DJ playlist on the Disc's SD card appears in Library › Playlists, read-only, in Engine's track order, and follows Engine automatically.

**Architecture:** After its pass, under the same SD leases, the ratings worker opens a second, read-only snapshot of `m.db` (new `ed_lib_*` API in `ui/enginedb.c`). It reads `Playlist` and `PlaylistEntity`, maps entries to Disc paths with the ratings matching, and compares the result with the identity table `DISKOS_ENGINE_PLAYLISTS` in `song.db` to make a plan (`ui/engineplaylists.c`, host-tested). The UI thread applies the plan in bounded slices from an LVGL timer (`ui/eplapply.c`) through the musicdb playlist API, and stores the plan's stamp only when every step succeeded.

**Tech Stack:** C (gnu11), vendored SQLite 3.46.1, LVGL 9.2.2, host tests with ASan/UBSan in `ui/tests` (fork per case, `CHECK`/`CASE_DONE` style of `ui/tests/enginedb_test.c`).

**Spec:** `docs/superpowers/specs/2026-12-15-engine-playlists-design.md`

## Global Constraints

- Engine is only read. `m.db` is opened with `SQLITE_OPEN_READONLY`, after the same refusals as ratings: `m.db-wal` present, header bytes 18/19 not both 1 (`ui/enginedb.c:437-462`), schema outside 3.0.0-3.0.3 (`ed_schema_supported`). Any refusal or error: no playlist changes at all.
- Never create, change or delete a Disc playlist whose PID is not in `DISKOS_ENGINE_PLAYLISTS`. Stock FiiO playlists and Kamil's own playlists are never touched.
- Engine wins: a Disc-side edit of an Engine playlist is replaced on the next change of its Engine list, never merged.
- Playlist writes happen on the UI thread only (`ui/musicdb.c:2226`).
- Names: titles trimmed, root first, joined with ` / `; an empty title reads `Untitled`. At most 159 bytes (`MDB_STR` 160 minus NUL), cut at a UTF-8 character boundary. Suffixes ` (Engine)` and ` (2)`, ` (3)`… as the spec says.
- One toast per applied plan that changed anything: `Engine playlists updated`. Hold on a song of an Engine playlist: `Engine playlists are read-only`.
- Read-only on the Disc: the playlist menu offers Export to SD only, holding a song removes nothing, and the Add to Playlist picker lists no Engine playlist.
- Repo rules (`agents/AGENTS.md`): verify then claim; fail closed and log (prefix `engineplaylists: `); minimal patch (UI binary only); honest limits in the docs; GPL header on new files (`/* SPDX-License-Identifier: GPL-3.0-or-later */` + `/* Copyright (C) 2026 diskOS contributors */`); no data from Kamil's card in the repo; commit messages cite file:line.

## Decisions this plan makes

The spec leaves these to the builder, or this plan refines it. Each is cheap to change before Task 2 starts.

1. **Second read-only snapshot.** Playlists use their own read-only open of `m.db`, not the ratings transaction. `ed_sync` stays as it is; the cost is reading `Track` twice when `m.db` changed.
2. **HASH covers the ordered paths only**, and NAME is compared on its own, so a renamed or moved list is renamed without rewriting its members. (The spec hashed name and paths together.)
3. **Replace = clear, then refill in slices**, not one transaction, so no UI tick does more than one slice. While a list refills it is briefly partial. `HASH = ''` marks an unfinished fill, which the next plan replaces.
4. **PID safety.** `mdb_playlist_delete` drops the identity row in its own transaction. `mdb_playlist_create` allocates above every identity PID, so a stale row can never point at a reused PID.
5. Name equality (duplicates, clash with Kamil's names) uses `ed_fold_cmp`, as path matching does.
6. **Creation order is Engine's tree order**: depth first, siblings by `nextListId`. Library › Playlists sorts by `ADD_TIME, ID` (`ui/musicdb.c:3611`), so the first import shows Engine's order after Kamil's own lists.
7. Lists with `isPersisted = 0` are skipped. A list with a missing parent or a parent cycle is skipped and logged.
8. **When an apply stops.** It stops, with no stamp, when playback leaves Local, a scan runs, or the card's media generation changes. An op on the playlist whose view is open is skipped, which also means no stamp. The next trigger (wake, card return, start-up, scan end) plans again.
9. When a plan has no ops, the worker writes the stamp itself.
10. **What the stamp covers.** It holds `m.db`'s mtime and size and the SONG fingerprint. The library uuid is kept in each identity row, so a new library shows up through mtime and size and the rows' uuid. The stamp does not cover the names of Kamil's own playlists: if he later names one of his own like an Engine list, the Engine list gets ` (Engine)` only at the next Engine or library change.
11. **Device check 2 (about 170 playlists) moves to Task 7.** The listing code has no cap (`ui/library.c:883-895`, `ui/npmenus.c:425-429`), and making 170 test playlists by hand only to delete them costs more than it tells. Checks 1 and 3 stay first (Task 1).

Facts from a read-only copy of Kamil's `m.db` (2026-12-16), used below:
- All 8 sibling chains and 162 entity chains are intact. The longest full name is 158 bytes; no title is empty or contains `/`.
- The Disc would show 162 of 166 lists, with 12,911 entries; the largest has 3,666. The 7 entries from another library are skipped. No two full names are equal.
- Chain ends and "no parent" are 0, following libdjinterop: `include/djinterop/engine/v2/playlist_table.hpp:68,71`, `playlist_entity_table.hpp:54`, and the ordering in `src/djinterop/engine/v2/playlist_table.cpp` (`sort_ids`).

## Review Focus

1. **Card swapped, lent to the Mixstream, or rescanned while a plan is half applied.** The apply stops at once, nothing from the stale plan is written, and the next pass plans again. (Task 3, `gate_*` tests.)
2. **Kamil's own or a stock playlist named like an Engine list, in any letter case.** His playlist is untouched, and the Engine one gets ` (Engine)`. (Task 2 `names_disc_clash_folded`; Task 3 `decide_never_foreign_pid`; Task 4 `prepare_disc_name_clash`.)
3. **A list renamed or moved to another folder on the Mixstream, with the same tracks.** It is renamed only, and its members are not rewritten. (Task 3 `decide_rename_only`.)
4. **A list whose tracks are all gone from the card or from another library, or that Engine emptied.** Its Disc playlist is deleted, not left empty. (Task 3 `decide_delete_gone`; Task 4 `prepare_skips_foreign_and_unmatched`.)
5. **An identity row whose playlist was deleted outside diskOS.** It is recreated, and never written into a reused PID. (Task 3 `decide_missing_pid`; Task 5 allocation change.)

## File Structure

- Create `ui/engineplaylists.h`, `ui/engineplaylists.c`: pure planning logic, identity and stamp SQL (taking a `sqlite3 *`, like `ed_rating_get`), and the worker-side Engine read (`epl_prepare`). Host-tested.
- Create `ui/eplapply.h`, `ui/eplapply.c`: plan hand-off between threads and the UI-thread apply timer. Device-tested.
- Create `ui/tests/engineplaylists_test.c`.
- Modify:
  - `ui/enginedb.c` and `ui/enginedb.h`: `ed_lib_*` snapshot, `ed_stamp_now`, `ed_has_cols`.
  - `ui/musicdb.c` and `ui/musicdb.h`: DDL in `db()`, Engine-playlist wrappers, `mdb_playlist_add_paths`, the delete and create changes, and the picker filter.
  - `ui/ratings.c`: call `epl_prepare` and the hand-off.
  - `ui/playlistview.c` and `ui/screens.h`: read-only view and `plview_current_pid`.
  - Build files: `ui/Makefile` (APP_SRCS) and `ui/tests/Makefile`.
  - Docs: `docs/TOUR.md` and `CHANGELOG.md`.
- Create `docs/superpowers/plans/2026-12-16-engine-playlists-decisions.md` (device numbers, rulings, evidence).

---

### Task 1: Device check before building (Kamil, on the Disc, no code)

Checks 1 and 3 of the spec, using the existing `.m3u` import. It writes one whole file in one transaction with the same per-path insert as `mdb_playlist_add_paths` (`ui/musicdb.c:3420-3424`, `:2519-2520`).

- [ ] **Step 1: Write `EngineCheck.m3u` for the largest Engine list.** On the Mac, save this as `engine_check_m3u.py` outside the repo. Run `python3 -I engine_check_m3u.py <copy of m.db> <folder>`, then copy the file to the card root, with the Disc connected as a USB drive.

```python
import sqlite3, sys
db, outdir = sys.argv[1], sys.argv[2]
c = sqlite3.connect(f"file:{db}?mode=ro", uri=True)
uuid = c.execute("SELECT uuid FROM Information").fetchone()[0]
lid = c.execute("SELECT listId FROM PlaylistEntity WHERE databaseUuid=? GROUP BY listId "
                "ORDER BY COUNT(*) DESC LIMIT 1", (uuid,)).fetchone()[0]
# every entity of the list: the chain runs through entries from other libraries too
rows = c.execute("SELECT e.id, IFNULL(e.nextEntityId,0), CASE WHEN e.databaseUuid=? THEN t.path END "
                 "FROM PlaylistEntity e LEFT JOIN Track t ON t.id=e.trackId WHERE e.listId=?", (uuid, lid)).fetchall()
by_next = {n: (i, p) for i, n, p in rows}
order, cur = [], by_next.get(0)
while cur:
    order.append(cur[1]); cur = by_next.get(cur[0])
order.reverse()
written = 0
with open(f"{outdir}/EngineCheck.m3u", "w", encoding="utf-8") as f:
    f.write("#EXTM3U\n#PLAYLIST:Engine check\n")
    for p in order:
        if p and p.startswith("../"): f.write(p[3:] + "\n"); written += 1
print(written, "entries of", len(rows))
```
Expected: `3666 entries of 3669`, or close to it.

- [ ] **Step 2: Import and time it.** On the Disc, run Settings › Library › Import Playlists and time it with a stopwatch, from the tap to the result toast. Record N (entries) and T (seconds).
- [ ] **Step 3: Play the list.** In Library › Playlists › Engine check:
  - Play: the first song starts.
  - Scroll to the end and tap the last song: it plays. Next does not hang.
  - Shuffle: a song starts.
  - Up Next opens.
- [ ] **Step 4: Clean up.** Delete Playlist on "Engine check", then delete `EngineCheck.m3u` from the card.
- [ ] **Step 5: Record the result.** Write N, T and `EPL_SLICE = max(50, min(500, floor(N * 0.15 / T)))` in `docs/superpowers/plans/2026-12-16-engine-playlists-decisions.md`. This keeps one tick near 150 ms.
  - If Step 3 fails, stop: big lists need a redesign (for example splitting them). Tasks 2-5 do not need these numbers; Task 6 does.

### Task 2: Chain order, names, member hash

**Files:**
- Create: `ui/engineplaylists.h`, `ui/engineplaylists.c`, `ui/tests/engineplaylists_test.c`
- Modify: `ui/tests/Makefile`

**Interfaces:**
- Produces (`ui/engineplaylists.h`):
  - `#define EPL_NAME_MAX 159`, `#define EPL_HASH_LEN 16`, `#define EPL_STAMP_MAX 128`
  - `typedef struct { int64_t id, next; } epl_link;`
  - `int epl_chain_order(const epl_link *items, size_t n, int64_t *out);`: 1 and `out` in chain order (0 ends the chain). For a broken chain (no tail, a repeated `next`, a cycle, an item not reached) it returns 0, with `out` in ascending id.
  - `void epl_utf8_cut(char *s, size_t max);`: cut in place to at most `max` bytes at a character boundary.
  - `int epl_join_path(const char *const *titles, size_t n, char *out, size_t cap);`: root first; 1 ok, 0 if it does not fit `cap`. Callers use cap 4096.
  - `typedef struct { int64_t list_id; const char *base; char name[EPL_NAME_MAX + 1]; } epl_name_in;`
  - `void epl_make_names(epl_name_in *items, size_t n, const char *const *disc_names, size_t nd);`
  - `void epl_hash_paths(const char *const *paths, size_t n, char out[EPL_HASH_LEN + 1]);`: FNV-1a 64 over each path's bytes followed by one `\n` byte, written as 16 lowercase hex digits.

`epl_make_names` rule, in this order:
1. key = base cut to 159 bytes.
2. Among items whose keys are fold-equal (`ed_fold_cmp`), sorted by `list_id`, the k-th (k ≥ 2) gets dup suffix ` (k)`.
3. If the key is fold-equal to any `disc_names` entry, the suffix starts with ` (Engine)`.
4. Suffix = ` (Engine)` (if any) followed by ` (k)` (if any); name = key cut to `159 - strlen(suffix)`, then the suffix.

- [ ] **Step 1: Write the failing tests** in `ui/tests/engineplaylists_test.c`, harness copied from `enginedb_test.c:1-30`:
  - `chain_in_order`: `{1,2},{3,0},{2,3}` gives 1,2,3, returns 1. `{7,0}` gives 7.
  - `chain_broken_fallback`, each returning 0 with ascending ids:
    - cycle `{1,2},{2,1}`;
    - two tails `{2,0},{1,0}`;
    - an unreached item `{1,0},{2,3},{3,2}`;
    - a dangling next `{1,9},{2,0}`.
  - `utf8_cut`: `"abł"` (4 bytes) cut to 3 gives `"ab"`; `"abc"` cut to 3 stays `"abc"`.
  - `join_path`: `{" DnB ","Liquid","Sunday"}` gives `"DnB / Liquid / Sunday"`; `{"","x"}` gives `"Untitled / x"`.
  - `names_dup_by_engine_id`: three items with base `"Mix"`, ids 9, 4, 7, give 4 `"Mix"`, 7 `"Mix (2)"`, 9 `"Mix (3)"`.
  - `names_disc_clash_folded`: disc `{"SUNDAY"}`, items 4 and 9 with base `"Sunday"`, give `"Sunday (Engine)"` and `"Sunday (Engine) (2)"`.
  - `names_cut_159`:
    - 200 × `a` gives 159 bytes;
    - 150 × `a` + `"żżżż"` (158 bytes) with a disc clash gives exactly `150×a + " (Engine)"`;
    - every output is valid UTF-8 and at most 159 bytes.
  - `names_cut_then_dup`: two bases equal in their first 159 bytes and different after give the second `" (2)"`, both at most 159 bytes.
  - `hash_paths`:
    - n = 0 gives `"cbf29ce484222325"`;
    - `{"a","b"}` differs from `{"b","a"}`, and `{"ab"}` differs from `{"a","b"}`;
    - the same input gives the same output.
- [ ] **Step 2: Add the test target and see it fail.** In `ui/tests/Makefile`, add target `engineplaylists_test: ../engineplaylists.c ../engineplaylists.h ../enginedb.c engineplaylists_test.c sqlite3_host.o`, built like `enginedb_test` (`-DED_TEST`). Add it to `run` and `clean`. Run `make -C ui/tests engineplaylists_test`: expected FAIL (undefined `epl_*`).
- [ ] **Step 3: Implement the five functions** in `ui/engineplaylists.c`, with the GPL header.
- [ ] **Step 4: Run the tests.** Run `make -C ui/tests engineplaylists_test && ui/tests/engineplaylists_test`. Expected: `9/9 passed`. `enginedb_test` stays at 56/56.
- [ ] **Step 5: Commit** `ui/engineplaylists.{c,h}`, `ui/tests/engineplaylists_test.c` and `ui/tests/Makefile`.

### Task 3: Identity table, stamp, plan decision, apply gate

**Files:** Modify `ui/engineplaylists.{c,h}` and `ui/tests/engineplaylists_test.c`.

**Interfaces:**
- Consumes: Task 2.
- Produces:
  - `extern const char EPL_DISC_DDL[];` = `CREATE TABLE IF NOT EXISTS DISKOS_ENGINE_PLAYLISTS(ENGINE_UUID TEXT NOT NULL, ENGINE_LIST_ID INTEGER NOT NULL, PID INTEGER NOT NULL UNIQUE, NAME TEXT NOT NULL, HASH TEXT NOT NULL, PRIMARY KEY(ENGINE_UUID, ENGINE_LIST_ID));`
  - `typedef struct { char *uuid; int64_t list_id; long pid; char *name; char *hash; } epl_ident;`
  - `typedef struct { int64_t list_id; char *name; char **paths; size_t npaths; char hash[EPL_HASH_LEN + 1]; } epl_list;`: `paths` is passed to the `const char *const *` parameters with an explicit cast (C does not convert `char **` implicitly).
  - `typedef enum { EPL_CREATE, EPL_REPLACE, EPL_RENAME, EPL_DELETE } epl_kind;`
  - `typedef struct { epl_kind kind; char *uuid; int64_t list_id; long pid; char *name; char hash[EPL_HASH_LEN + 1]; char **paths; size_t npaths; } epl_op;`: `pid` is 0 for CREATE.
  - `typedef struct { epl_op *ops; size_t nops; char stamp[EPL_STAMP_MAX]; uint64_t media_gen; } epl_plan;`, and `void epl_plan_free(epl_plan *p);` (frees everything and zeroes `*p`; safe on a zeroed plan).
  - `int epl_identity_load(sqlite3 *d, epl_ident **out, size_t *n);`: 1 ok.
  - `int epl_identity_put(sqlite3 *d, const char *uuid, int64_t list_id, long pid, const char *name, const char *hash);`: `INSERT OR REPLACE`; 1 ok.
  - `int epl_identity_update(sqlite3 *d, long pid, const char *name, const char *hash);`: 1 when exactly one row changed.
  - `int epl_identity_drop(sqlite3 *d, const char *uuid, int64_t list_id);`, `int epl_identity_drop_pid(sqlite3 *d, long pid);`: 1 ok, also when no row matched.
  - `int epl_is_engine(sqlite3 *d, long pid);`: 1, 0 or -1 (error).
  - `long long epl_max_pid(sqlite3 *d, int *ok);`
  - `int epl_stamp_get(sqlite3 *d, char *out, size_t cap);`: 1 found, 0 none, -1 error. `int epl_stamp_set(sqlite3 *d, const char *stamp);`. Both use meta key `engine_playlists_stamp` in `DISKOS_ENGINE_META`.
  - `int epl_decide(const char *uuid, const epl_list *lists, size_t nl, const epl_ident *idents, size_t ni, const long *pids, size_t np, epl_plan *out);`: 1 ok, 0 out of memory. It copies every string, so the plan owns its data.
  - `typedef enum { EPL_GO, EPL_SKIP_OP, EPL_ABANDON } epl_gate;` and `epl_gate epl_apply_gate(int local, int scanning, uint64_t gen_now, uint64_t gen_plan, long open_pid, long op_pid);`

`epl_decide` rules:
1. An identity whose uuid differs from `uuid`, or whose list is absent from `lists`, gets DELETE (its own uuid, list id and pid).
2. For each list, in the given order: no identity, or the identity's pid not in `pids`, gets CREATE.
3. Otherwise, a hash that differs gets REPLACE (identity pid, new name and paths).
4. Otherwise, a name that differs (byte compare) gets RENAME.
5. Otherwise, nothing.

All DELETEs come first, then the other ops in list order.

`epl_apply_gate` rules:
- ABANDON if `!local`, `scanning`, or `gen_now != gen_plan`.
- SKIP_OP if `op_pid > 0 && op_pid == open_pid`.
- Else GO.

- [ ] **Step 1: Write the failing tests.**
  - `ddl_idempotent`: `EPL_DISC_DDL` and `ED_DISC_DDL` run twice on a new database, each returning `SQLITE_OK`.
  - `identity_roundtrip`: put (u,1,5,"A","h1") and (u,2,6,"B","h2"); load gives 2 rows; `update(5,"A2","h3")` is 1; `is_engine(5)` is 1 and `is_engine(3)` is 0; `max_pid` is 6; `drop(u,1)` and `drop_pid(6)` leave 0 rows; `drop_pid(99)` is 1.
  - `identity_pid_unique`: put (u,1,5) then (u,2,5) leaves one row, list 2.
  - `stamp_roundtrip`: get returns 0; set `"a|b|c"`; get returns 1 and `"a|b|c"`.
  - `decide_first_import`: no identities, lists 4 then 9, give CREATE 4 then CREATE 9, both pid 0.
  - `decide_keep`: identity with the same hash and name gives `nops == 0`.
  - `decide_replace`: a different hash gives one REPLACE with the identity's pid and the list's name, paths and hash.
  - `decide_rename_only`: same hash and a different name give one RENAME with `npaths == 0`.
  - `decide_delete_gone`: identity for list 7 and lists {4} give `ops[0]` = DELETE pid of 7, then CREATE 4.
  - `decide_uuid_change`: identities with uuid `"old"` and lists for `"new"` give a DELETE for each old row first, then CREATEs.
  - `decide_missing_pid`: identity pid 12 with 12 not in `pids` gives CREATE (pid 0).
  - `decide_never_foreign_pid`: `pids` {3,12}, identity pid 12 only, any lists: no op has pid 3.
  - `gate_cases`:
    - (local 0) gives ABANDON; scanning 1 gives ABANDON; gen 2 vs 1 gives ABANDON;
    - open 12 and op 12 give SKIP_OP; open 12 and op 13 give GO;
    - open 0 and op 0 give GO; open 0 and op 5 give GO.
- [ ] **Step 2: Run them and see them fail.** Run `make -C ui/tests engineplaylists_test && ui/tests/engineplaylists_test`: expected FAIL.
- [ ] **Step 3: Implement** in `ui/engineplaylists.c`.
- [ ] **Step 4: Run them and see them pass.** Expected `22/22 passed`.
- [ ] **Step 5: Commit.**

### Task 4: Read Engine into a plan (worker side)

**Files:** Modify `ui/enginedb.{c,h}`, `ui/engineplaylists.{c,h}` and `ui/tests/engineplaylists_test.c`.

**Interfaces:**
- Consumes: Tasks 2 and 3. Inside `enginedb.c`: `open_disc`, `engine_precheck`, `engine_gate`, `load_engine`, `load_disc`, `match_rows`, `fmt_stat`, `read_meta`'s SONG fingerprint (`ui/enginedb.c:373-640`).
- Produces (`ui/enginedb.h`):
  - `typedef struct ed_lib ed_lib;`
  - `ed_result ed_lib_open(const ed_config *cfg, ed_lib **out);`:
    - order: song.db via `open_disc`; `stat(m.db)` (ENOENT gives `ED_NO_LIBRARY`); `engine_precheck`; open with `SQLITE_OPEN_READONLY` and busy timeout `ED_BUSY_MS`; `BEGIN`; `engine_gate`; WAL re-check; `load_engine`; `load_disc`; `match_rows`;
    - on `ED_OK` the read transaction stays open until close;
    - nothing is written to `m.db`, and a hot journal fails the open (`SQLITE_READONLY_ROLLBACK`, an error).
  - `sqlite3 *ed_lib_engine(const ed_lib *l);`, `sqlite3 *ed_lib_disc(const ed_lib *l);`, `const char *ed_lib_uuid(const ed_lib *l);`
  - `const char *ed_lib_disc_path(const ed_lib *l, int64_t track_id);`: the matched Disc path, or NULL (bsearch over sorted id-to-index pairs).
  - `void ed_lib_close(ed_lib *l);`
  - `ed_result ed_stamp_now(const ed_config *cfg, sqlite3 *disc, char *out, size_t cap);`: `"<mtime>|<size>|<COUNT(*)>,<MAX(ID)>"`, in `fmt_stat` format plus the SONG fingerprint; `ED_NO_LIBRARY` if m.db is absent.
  - `int ed_has_cols(sqlite3 *db, const char *sql, const char *const *cols, int n, const char **missing, int *rc);`: today's static `has_cols` (`ui/enginedb.c:465`), made public under this name.
- Produces (`ui/engineplaylists.h`): `ed_result epl_prepare(const ed_config *cfg, epl_plan *out);`.

`epl_prepare` steps:
1. Open song.db with busy timeout 2000 ms and run `ED_DISC_DDL` and `EPL_DISC_DDL`. Build the stamp with `ed_stamp_now`. If it equals `epl_stamp_get`, return `ED_UNCHANGED` without opening Engine.
2. Call `ed_lib_open` and pass any failure through.
3. Check columns with `ed_has_cols`:
   - `Playlist`: id, title, parentListId, nextListId, isPersisted;
   - `PlaylistEntity`: id, listId, trackId, databaseUuid, nextEntityId;
   - a missing column gives `ED_UNSUPPORTED` and a log line.
4. Read both tables in the `ed_lib` snapshot. Per list, order all its entities with `epl_chain_order`, before filtering, since the chain runs through every entity. Then drop entities whose `databaseUuid` differs from the library uuid, and those with no `ed_lib_disc_path`.
5. Skip `isPersisted = 0`. Walk parents up to depth 32 to build the name; a missing parent or a cycle skips the list. Keep lists with at least one path.
6. Read the Disc side:
   - tree order: depth first from parent 0, siblings by `epl_chain_order` over `(id, nextListId)`;
   - names via `epl_make_names`, with disc names from `PLAYLIST_INFO` whose ID is not an identity PID (a missing table means none);
   - pids = `SELECT ID FROM PLAYLIST_INFO`;
   - call `epl_decide`.
7. If `nops == 0`, call `epl_stamp_set` and return `ED_OK` with an empty plan. Otherwise copy the stamp into `out->stamp` and return `ED_OK`.
8. Log one line: `engineplaylists: plan <res>: lists L, entries E, foreign F, unmatched U, ops C/R/N/D`. Log one more line for each broken chain or skipped list.

- [ ] **Step 1: Write the failing tests.**

  The fixture builds `<card>/Engine Library/Database2/m.db` (rollback journal) with:
  - `Information`;
  - `Track(id, path, filename, fileBytes, rating)`;
  - `Playlist` and `PlaylistEntity` with the 3.0.x columns of libdjinterop `schema_3_0_0.cpp:367-378`.

  song.db holds `SONG(ID, PATH, IS_CUE, IS_ISO)`, both DDLs and `PLAYLIST_INFO(ID INTEGER PRIMARY KEY, NAME TEXT, ADD_TIME INT8)`.

  - `prepare_first_import`: `DnB`(1, parent 0) holds a, b; `Liquid`(2, parent 1) holds c; `Chill`(3, parent 0) is empty. Expected ops: CREATE `"DnB"` [a, b], then CREATE `"DnB / Liquid"` [c], and nothing for Chill.
  - `prepare_entity_order_follows_chain`: entities 10, 11, 12 chained 11→10→12 give paths in that order.
  - `prepare_skips_foreign_and_unmatched`: one entity with `databaseUuid` `"other"` and one whose path is not in SONG are both excluded; a list holding only those gets no op.
  - `prepare_broken_chain_orders_by_id`: two tails give paths by ascending entity id.
  - `prepare_unchanged_stamp`: after a zero-op prepare, create `m.db-wal`; the next call returns `ED_UNCHANGED`, not `ED_UNSUPPORTED`.
  - `prepare_wal_refused`: `m.db-wal` and no stamp give `ED_UNSUPPORTED`, `nops == 0`.
  - `prepare_unknown_schema`: 3.1.0 gives `ED_UNSUPPORTED`.
  - `prepare_missing_playlist_column`: `Playlist` without `nextListId` gives `ED_UNSUPPORTED`.
  - `prepare_no_library`: no m.db gives `ED_NO_LIBRARY`; existing identity rows are unchanged.
  - `prepare_engine_untouched`: m.db is byte-identical before and after a prepare that returns ops.
  - `prepare_zero_ops_writes_stamp`: matching identities give `nops == 0`; the next call returns `ED_UNCHANGED`.
  - `prepare_disc_name_clash`: own playlist `"dnb"` (pid 3) gives CREATE `"DnB (Engine)"`, and no op has pid 3.
- [ ] **Step 2: Run and see them fail.**
- [ ] **Step 3: Implement** the `ed_lib_*` functions, `ed_stamp_now` and `ed_has_cols` in `ui/enginedb.c` without changing `ed_sync`. Then implement `epl_prepare`.
- [ ] **Step 4: Run all host tests.** Expected: `engineplaylists_test` 34/34 and `enginedb_test` 56/56.
- [ ] **Step 5: Commit.**

### Task 5: musicdb.c: Engine-playlist writes and the picker filter

**Files:** Modify `ui/musicdb.c` and `ui/musicdb.h`.

**Interfaces:**
- Consumes: Task 3 (`EPL_DISC_DDL`, `epl_identity_*`, `epl_is_engine`, `epl_max_pid`, `epl_stamp_set`).
- Produces (`ui/musicdb.h`):
  - `int  mdb_playlist_is_engine(long pid);`: 1, 0, or -1 for an error.
  - `int  mdb_playlist_add_paths(long pid, const char *const *paths, int n);`: in order; held or unknown paths are skipped; returns the count added, or -1 (nothing added).
  - `long mdb_engine_playlist_create(const char *uuid, long long list_id, const char *name);`: playlist plus identity (`HASH ""`) in one transaction; returns the pid, or 0.
  - `int  mdb_engine_playlist_clear(long pid, const char *name);`: members removed, renamed if the name differs, `HASH ""`; 1 ok, 0 if the pid is not an Engine playlist.
  - `int  mdb_engine_playlist_rename(long pid, const char *name, const char *hash);`
  - `int  mdb_engine_playlist_finish(long pid, const char *name, const char *hash);`
  - `int  mdb_engine_playlist_delete(const char *uuid, long long list_id, long pid);`
  - `int  mdb_engine_playlists_stamp_set(const char *stamp);`

Changes, each fail closed:
1. In `db()` (`ui/musicdb.c:126`), run `EPL_DISC_DDL` right after `ED_DISC_DDL`, with the same busy handling.
2. In `mdb_playlist_create` (`ui/musicdb.c:2417`), include `epl_max_pid(d, &ok)` in `hi`; if `!ok`, roll back and return 0.
3. In `mdb_playlist_delete` (`ui/musicdb.c:3083`), call `epl_identity_drop_pid(d, pid)` inside its transaction; a failure rolls back and returns 0.
4. In `mdb_playlists` (used only by the picker, `ui/npmenus.c:429`), add `AND ID NOT IN (SELECT PID FROM DISKOS_ENGINE_PLAYLISTS)`. `mdb_playlists_counted` (Library) is unchanged.
5. `mdb_playlist_add_paths` uses the SQL of `mdb_playlist_add_song_ex` (`ui/musicdb.c:2519-2520`) in one SAVEPOINT, structured like `mdb_playlist_add_ids` (`:2658-2677`).
6. The wrappers:
   - create, clear, rename and finish run in `BEGIN IMMEDIATE … COMMIT`;
   - clear, rename and finish first require `epl_is_engine(d, pid) == 1`;
   - they reuse `mdb_playlist_create` and `mdb_playlist_rename`, whose savepoints nest (`:2441`, `:3066`).
7. `mdb_engine_playlist_delete` makes its checks before any transaction, because `mdb_playlist_delete` opens its own `BEGIN`:
   - the identity `(uuid, list_id)` has this pid and the pid is in `PLAYLIST_INFO`: call `mdb_playlist_delete(pid)`;
   - the pid is absent from `PLAYLIST_INFO`: call `epl_identity_drop(uuid, list_id)`;
   - anything else: return 0.

musicdb.c has no host harness. The SQL these wrappers run is tested in Task 3; the glue is checked here by compiling and on the device in Task 7.

- [ ] **Step 1: Implement changes 1-7.**
- [ ] **Step 2: Syntax check.** Run `gcc -fsyntax-only -std=gnu11 -D_GNU_SOURCE -DLV_CONF_INCLUDE_SIMPLE -I. -I.. -Ilvgl/.. -Ithird_party/freetype-2.13.3/include -Ithird_party/harfbuzz-14.6.0/src -Ithird_party/mbedtls-3.6.7/include -Ithird_party/mbedconfig '-DMBEDTLS_CONFIG_FILE="airplay_mbedtls_config.h"' -Wall musicdb.c` in `ui/`. Expected: no output.
- [ ] **Step 3: Re-run the host tests.** Run `make -C ui/tests engineplaylists_test enginedb_test` and run both. Expected: unchanged counts.
- [ ] **Step 4: Commit.**

### Task 6: Hand-off, UI apply, read-only playlist view

**Files:**
- Create: `ui/eplapply.h`, `ui/eplapply.c`
- Modify: `ui/ratings.c`, `ui/playlistview.c`, `ui/screens.h`, `ui/Makefile`

**Interfaces:**
- Consumes:
  - Task 1: `EPL_SLICE`;
  - Task 3: `epl_plan`, `epl_apply_gate`, `epl_plan_free`;
  - Task 4: `epl_prepare`;
  - Task 5: the `mdb_engine_*` functions, `mdb_playlist_add_paths`, `mdb_playlist_is_engine`.
- Produces:
  - `ui/eplapply.h`:
    - `#define EPL_SLICE <Task 1 value>`, `#define EPL_TICK_MS 40`
    - `int epl_ui_busy(void);`: any thread; a plan is waiting or being applied.
    - `int epl_ui_offer(epl_plan *plan);`: worker; takes ownership and zeroes `*plan` unless busy; 1 if taken.
    - `void epl_ui_poll(void);`: UI thread; starts the apply timer for a waiting plan.
  - `ui/screens.h`: `long plview_current_pid(void);`: the playlist whose view is showing, or 0.

Changes:
1. **`ui/ratings.c` `run_pass`** (`:68-104`), after `ed_sync` and before `sd_write_end()`:
   - only when `r` is not `ED_NO_LIBRARY`, `ED_UNSUPPORTED`, `ED_BUSY` or `ED_ABORTED`, and `!epl_ui_busy()`:
   - call `epl_prepare(&cfg, &plan)`;
   - on `ED_OK` with `nops > 0`, set `plan.media_gen = sd_io_media_generation()`; if `epl_ui_offer(&plan)` takes it, call `ui_notify(UI_WAKE_RATINGS)`;
   - always `epl_plan_free(&plan)`, and log `ratings: playlists <result>`.
   - `ratings_poll_ui` calls `epl_ui_poll()`.
2. **`ui/eplapply.c` timer**, every `EPL_TICK_MS`:
   - Call `epl_apply_gate(playback_source() == PB_SRC_LOCAL, scanner_active(), sd_io_media_generation(), plan.media_gen, plview_current_pid(), pid)`. Here `pid` is `op.pid`; for a CREATE, it is the new pid once the playlist exists.
   - ABANDON: log `engineplaylists: apply stopped: <reason>`, free the plan, clear busy, no stamp.
   - SKIP_OP: mark the plan incomplete and move to the next op.
   - GO: do one unit, which is one of:
     - CREATE: `mdb_engine_playlist_create`;
     - REPLACE: `mdb_engine_playlist_clear`;
     - RENAME: `mdb_engine_playlist_rename`;
     - DELETE: `mdb_engine_playlist_delete`;
     - one `EPL_SLICE` of `mdb_playlist_add_paths`;
     - `mdb_engine_playlist_finish` after a list's last slice.
   - A failed unit ends the apply like ABANDON, logging the op kind and pid.
   - After the last op:
     - if complete, call `mdb_engine_playlists_stamp_set(plan.stamp)`;
     - if any unit changed something, call `ui_toast(tr("Engine playlists updated"))`;
     - if `screen_current() == SCR_LIBRARY`, call `library_refresh()`;
     - delete the timer and clear busy.
3. **`ui/playlistview.c`**:
   - In `plv_reload_read`, cache `g_is_engine = mdb_playlist_is_engine(g_pid) != 0`; an error counts as Engine, which fails closed.
   - In `open_menu_cb` (`:279-302`), an Engine playlist gets a card holding only `Export to SD`, sized for one button with the same 12 px margins.
   - In `plv_remove_cb` (`:57`), an Engine playlist gets `ui_toast("Engine playlists are read-only")` and returns.
   - The hint `Hold a song to remove it` (`:129`) is not shown for an Engine playlist.
   - `plview_current_pid()` returns `screen_current() == SCR_PLVIEW ? g_pid : 0`.
4. **`ui/Makefile` APP_SRCS**: add `$(APP)/engineplaylists.c $(APP)/eplapply.c` after `$(APP)/ratings.c`.

- [ ] **Step 1: Implement changes 1-4.**
- [ ] **Step 2: Check the build.**
  - Syntax check `eplapply.c`, `ratings.c` and `playlistview.c` with the Task 5 command. Expected: no output.
  - Run `make -C ui check-theme`. Expected: pass.
- [ ] **Step 3: Device build.** Run `sh tools/build-ui-docker.sh`. Expected: `ui/mq_ui` builds and `file ui/mq_ui` reports MIPS, statically linked.
- [ ] **Step 4: Commit.**

### Task 7: Docs, real-library check, on-device checklist

**Files:**
- Modify: `docs/TOUR.md` (the Playlists section, and one line in Ratings and Engine DJ pointing to it), `CHANGELOG.md` (Unreleased › Added)
- Append to: `docs/superpowers/plans/2026-12-16-engine-playlists-decisions.md`

- [ ] **Step 1: Docs.** Describe:
  - what appears;
  - the naming (folder path, ` (Engine)`, ` (2)`);
  - read-only on the Disc (Export to SD only, the hold toast, not in Add to Playlist);
  - updates when the card returns or the Disc wakes, with the toast;
  - no changes while beaming or scanning.

  Honest limits:
  - only tracks on this card that the Disc has scanned;
  - entries from another Engine library are skipped;
  - folders are flattened into names;
  - smart lists are not read;
  - edits made on the Disc to an Engine playlist are replaced on its next Engine change;
  - Engine is only read.
- [ ] **Step 2: Real-library check** on a copy of Kamil's `m.db`. Use a throwaway driver outside the repo, like the BPM check of 2026-12-16, with SONG built from Engine's resolved paths. Expected:
  - `ED_OK`, 162 CREATE ops, 12,911 paths, the largest 3,666;
  - no name with a suffix; foreign 7;
  - `m.db` byte-identical.

  After `epl_stamp_set(plan.stamp)`, the second call returns `ED_UNCHANGED`. Record the numbers in the decisions file.
- [ ] **Step 3: Device checklist (Kamil).** Record each result in the decisions file.
  1. Back up `Engine Library` as for ratings. Install the build.
  2. Card in, Disc awake: `Engine playlists updated` appears. Library › Playlists shows the Engine lists in Engine order after his own; the UI scrolls and opens screens during the import. Note how long the import takes.
  3. Check 2 of the spec: the list of about 170 playlists scrolls, and playlists at its start and end open.
  4. The largest Engine list plays, and Shuffle works.
  5. On an Engine list: the menu shows Export to SD only, holding a song shows the read-only toast, and Add to Playlist does not list it.
  6. On the Mixstream: rename one list, add a track to another, delete a third. With the card back, all three changes show, and the deleted one is gone.
  7. His own playlists are unchanged (names and songs).
  8. With Beam on, nothing is applied; after returning to Local and a wake, the changes are applied.
- [ ] **Step 4: Commit** the docs and the decisions file.
