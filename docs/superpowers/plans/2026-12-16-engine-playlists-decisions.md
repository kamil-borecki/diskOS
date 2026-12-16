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
- `seen` never checked in the tree walk (a Playlist id 0 would duplicate lists).
- Chain-before-filter, sibling order and "no stamp when ops" untested.
- Identity NAME stored untrimmed vs trimmed PLAYLIST_INFO.
- Create can orphan an Engine playlist if planning ever overlapped an apply (serialized by epl_ui_busy).
- Unlogged refusals in mdb_engine_playlist_delete and the picker query.
- Stamp written on the tick after the last unit without a gate check.
- SKIP_OP and busy-skip are not logged.

## Verification evidence

- Host tests (`ui/tests`, ASan/UBSan): `engineplaylists_test` 34/34, `enginedb_test` 56/56. (`config_test` fails `failed_persist_retry` when run as root here, a read-only-directory assertion; unrelated to this feature.)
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
