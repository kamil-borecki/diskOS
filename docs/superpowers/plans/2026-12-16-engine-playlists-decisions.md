# Engine DJ playlists: decisions, evidence and open items

Plan: `docs/superpowers/plans/2026-12-16-engine-playlists.md`. Branch `star-ratings`.

## Controller rulings

1. Ruling 1: Tasks 2-6 ran before the device check (Task 1); EPL_SLICE = 200 provisional; Task 1 Step 3 still gates shipping.
2. Ruling 2: the device checklist (Task 7 Step 3) is Kamil's.
3. Ruling 3: tests/engineplaylists_test added to ui/.gitignore.
4. Ruling 4: the stamp's SONG part uses the existing "%lld:%lld" fingerprint, not "<COUNT>,<MAX>".
5. Ruling 5: the picker filter is in mdb_playlists only; Library keeps listing Engine playlists.
6. Ruling 6: a failed apply unit is retried on later ticks, up to 5 attempts, because song.db's UI connection has busy_timeout 0.
7. Ruling 7: engineplaylists.c was added to APP_SRCS in Task 5 so every commit links; Task 6 added eplapply.c.
8. Ruling 8: the device build (tools/build-ui-docker.sh) needs Kamil's stock sysroot and FFmpeg archive; verified here by syntax and object link checks only.
9. Ruling 9: media_gen captured after epl_prepare (plan text) left for the final review.
10. Ruling 10: the docs, not the code, were corrected for playlists during a blocked ratings sync: playlists only read Engine and need no backup, so they keep updating.
11. Ruling 11: Engine fills use `mdb_engine_playlist_add_paths` (identity-checked, without PL_NODUP) plus per-list path de-dup in `epl_prepare`; no index on the shared CUSTOM_PLAYLIST table (it would change the player's order).
12. Ruling 12: the final review's recommended items were taken in the same fix wave (create guard, five tests, logging, sync request after a failed unit, wait instead of skip mid-fill, O(n log n) chain order, TOUR wording).
13. Ruling 13: the sync request after a failed-retry stop is capped at 3 in a row, reset when an apply completes, so a permanently failing unit cannot re-plan every ~2 s.
14. Ruling 14 (open): if stock gives a new list the LIST_ID of an Engine list deleted in the same stock session, diskOS still treats it as Engine (registry step -1 sees an index row, step 1 sees PLAYLIST_INFO); stock's id allocation is unverified, so this waits for device item 9. If it happens, a later Engine change could clear that stock list.
15. Ruling 15 (open): the registry sync now also deletes from DISKOS_ENGINE_PLAYLISTS, so it depends on that table existing; `db()` creates it on every open.

## Deferred minor findings (for Kamil and the final review)

- Chain duplicate-id branch untested.
- Fold-equal Engine duplicates differing in case untested.
- Suffix cut mid-character untested.
- Suffixed names not re-checked (lists "Mix","Mix","Mix (2)" give two "Mix (2)").
- Unchecked sqlite3_bind returns (OOM-only).
- decide_never_foreign_pid weak.
- epl_decide OOM paths unexecuted.
- SQL errors logged as "out of memory" in epl_prepare readers.
- ed_stamp_now overflow unlogged.
- Depth > 32 children logged with the wrong reason.
- `seen` never checked in the tree walk (a Playlist id 0 would duplicate lists). Fixed, see Final review fixes.
- Chain-before-filter, sibling order and "no stamp when ops" untested. Fixed, see Final review fixes.
- Identity NAME stored untrimmed vs trimmed PLAYLIST_INFO.
- Create can orphan an Engine playlist if planning ever overlapped an apply (serialized by epl_ui_busy).
- Unlogged refusals in mdb_engine_playlist_delete and the picker query.
- Stamp written on the tick after the last unit without a gate check.
- SKIP_OP and busy-skip are not logged. Fixed, see Final review fixes.

## Final review fixes

1. Stale identity after a stock-side delete: registry step -1 now deletes the `DISKOS_ENGINE_PLAYLISTS` rows of the playlists it drops (before the `DISKOS_PL_SYNCED` delete, checked), and step 1 deletes any identity row with an adopted id (checked); the no-change fast path is intact (ui/musicdb.c, `mdb_playlist_sync_registry`).
2. Playlist row with id 0: `walk()` skips a child with `seen` set or id 0 and logs the id-0 skip once (ui/engineplaylists.c); `mdb_engine_playlist_create` refuses when (uuid, list_id) already has an identity row whose PID is in PLAYLIST_INFO (ui/musicdb.c). Test `prepare_id0_row_ignored` (fails without the fix).
3. Fill slices: `mdb_playlist_add_paths` is replaced by `mdb_engine_playlist_add_paths` (Engine playlists only, one SAVEPOINT, no `PL_NODUP`, no index added); `epl_prepare` de-duplicates each list's Disc paths keeping the first, O(n log n). Host benchmark (SQLite 3 host build, SONG 15,000 rows indexed on PATH, 200-entry slice, best of 5): with `PL_NODUP` 3.2 / 38.2 / 75.3 ms at 0 / 6,000 / 13,000 existing rows; without it 1.5 / 1.6 / 1.8 ms. Test `prepare_dedups_paths`.
4. Media generation is read right after `sd_io_begin()` succeeds in `run_pass` and assigned to the plan (ui/ratings.c). Ruling 9 is closed.
5. Tests added: `prepare_id0_row_ignored`, `prepare_chain_before_filter`, `prepare_sibling_order_by_next`, `prepare_no_stamp_with_ops`, `prepare_dedups_paths`, `chain_large`.
6. Logging: one `engineplaylists:` line when an op is skipped for an open view, one when the worker skips planning because an apply is busy; after an apply stops because a unit failed its retries, `ratings_request_sync()` is called (not after beaming, scan or media-change stops; at most 3 times in a row, reset when an apply completes, so a failure that repeats cannot loop).
7. Open view mid-fill: an op that has already created or cleared its playlist waits (does nothing that tick, logged once) instead of being skipped; an op not yet started is still skipped.
8. `epl_chain_order` is O(n log n) (sort by next, binary search for the predecessor); same contract, existing chain tests unchanged, plus `chain_large` (5,000 items).
9. TOUR and CHANGELOG: lists are ordered by when they were added; the Decision 10 limit; an interrupted update can leave a list partly filled; triggers are start-up, wake, card return, end of a scan and a rating set on the Disc (ui/main.c:158, :1349, :1363, :2028; ui/ratings.c `ratings_set`); the "never changed" claim now says by this import and describes the stock-side delete.

## Verification evidence

- Host tests (`ui/tests`, ASan/UBSan): `engineplaylists_test` 40/40 (34 before the final review fixes), `enginedb_test` 56/56. (`config_test` fails `failed_persist_retry` when run as root here, a read-only-directory assertion; unrelated to this feature.)
- Real-library check, 2026-12-16, on a read-only copy of Kamil's `m.db` in a scratch directory outside the repo (SONG built from every Engine path starting with `../`; no titles or paths recorded here):
  - First `epl_prepare`: ED_OK; 162 CREATE, 0 REPLACE, 0 RENAME, 0 DELETE; 12911 paths; largest list 3666; 0 names with an ` (Engine)` or ` (k)` suffix.
  - Summary log line: `lists 162, entries 12911, foreign 7, unmatched 0, ops 162/0/0/0`.
  - After `epl_stamp_set(plan.stamp)`, the second `epl_prepare` returned ED_UNCHANGED.
  - `m.db` byte-identical to the original afterwards (`cmp`).
  - All match the plan's expected values.

## Pending (Kamil, on device)

Not run by the builder. Results to be filled in; measured numbers are empty.

- Task 1 (device check, gates shipping; sets the real EPL_SLICE): pending (Kamil, on device). Measured slice time and value: ______
- Task 7 Step 3 checklist: pending (Kamil, on device).
  1. Back up `Engine Library` as for ratings. Install the build. Result: ______
  2. Card in, Disc awake: `Engine playlists updated` appears; Library > Playlists shows the Engine lists in Engine order after his own; the UI scrolls and opens screens during the import. Import duration: ______
  3. Spec check 2: the list of about 170 playlists scrolls; playlists at its start and end open. Result: ______
  4. The largest Engine list plays, and Shuffle works. Result: ______
  5. On an Engine list: the menu shows Export to SD only, holding a song shows the read-only toast, Add to Playlist does not list it. Result: ______
  6. On the Mixstream: rename one list, add a track to another, delete a third. With the card back, all three changes show and the deleted one is gone. Result: ______
  7. His own playlists are unchanged (names and songs). Result: ______
  8. With Beam on, nothing is applied; after returning to Local and a wake, the changes are applied. Result: ______
  9. In the stock UI delete the most recently imported Engine list, then create a stock list, return to diskOS: the new stock list is not read-only and appears in Add to Playlist. Note the new list's LIST_ID and whether it equals the deleted list's (Ruling 14). Result: ______
  10. Record the first-import time on the device for all lists (a shipping gate, not only Task 1's single list). Result: ______
