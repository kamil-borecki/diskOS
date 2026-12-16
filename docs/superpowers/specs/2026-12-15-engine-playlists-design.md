# Engine DJ playlists on the Disc

Status: approved 2026-12-16 (plan: `docs/superpowers/plans/2026-12-16-engine-playlists.md`) · 2026-12-15 · kamil-borecki/diskOS (builds on the `star-ratings` branch)

## Intent

Kamil builds playlists on his Numark Mixstream Pro (Engine DJ OS), which uses the Disc's SD card as
its drive. He wants those playlists on the Disc in Library › Playlists, so he can listen to what he
prepares for a set while out, and rate the tracks as he goes (the star-ratings feature).

## Facts this design rests on

### Kamil's card (`m.db` copy, 2026-12-15, read-only)
- 166 rows in `Playlist`, all `isPersisted = 1`; 12,918 rows in `PlaylistEntity`; the largest list
  has 3,669 entries; 4 lists are empty; no `Smartlist` rows.
- Folders: lists nest through `parentListId` (0 = top). Depths 0/1/2 hold 14/61/91 lists. 7 lists
  have children; 5 of those also hold tracks themselves.
- 2 titles appear twice in different folders; 3 titles contain non-ASCII; the longest title is 136
  characters.
- 7 entities have a `databaseUuid` different from `Information.uuid` (tracks from another library).
  No entity points at a track with a NULL path. No list holds the same track twice.
- Order: `PlaylistEntity.nextEntityId` links a list's entries (0 ends the chain);
  `Playlist.nextListId` orders siblings (schema 3.0.x, libdjinterop `schema_3_0_2.cpp`).

### diskOS today
- Playlists are flat: `PLAYLIST_INFO(ID, NAME, ADD_TIME)` names them, the shared `CUSTOM_PLAYLIST`
  holds members, and on V2.57 the stock index `CUSTOM_PLAYLIST_INDEX` mirrors the names, kept in step
  by `mdb_playlist_create/rename/delete` and `mdb_playlist_sync_registry` (`ui/musicdb.c:2262`).
  Ids are allocated above every known id so stock playlists are never overwritten (`ui/musicdb.c:2414`).
- `mdb_playlist_create`, `mdb_playlist_add_ids`, `mdb_playlist_delete` exist; playlist creation and
  import are UI-thread-only (`ui/musicdb.c:2209`). A playlist never holds the same path+track twice
  (`PL_NODUP`, `ui/musicdb.c:2203`). Names are at most `MDB_STR` (160) bytes, trimmed.
- Settings › Library › Import Playlists imports `.m3u` files, new ones only.
- The ratings work already provides: Engine path matching (`ed_fold_cmp`, `ed_resolve_path`), the
  schema gate (3.0.0–3.0.3), a worker that runs under the SD leases on card return, start-up, wake
  and scan end (`ui/ratings.c`), and a UI wake topic `UI_WAKE_RATINGS`.

## Goals

1. Every Engine playlist that holds tracks on this card appears in Library › Playlists, in Engine's
   track order.
2. Kept up to date automatically, one way (Engine → Disc), whenever the ratings sync runs: new
   Engine lists appear, changed ones are refreshed, deleted or emptied ones disappear.
3. Engine playlists are read-only on the Disc. Kamil's own Disc playlists and any stock FiiO
   playlists are never touched.
4. The Engine library is only read by this feature, never written.

## Non-goals

- Disc → Engine (creating or editing Engine playlists from the Disc).
- Smart playlists (none on Kamil's card); folders as a browsable tree on the Disc.
- Tracks that are not files on this card (other-library entities, unmatched tracks).

## Anti-goals

- Losing or altering a Disc-made or stock playlist.
- Duplicated Engine playlists piling up after repeated syncs.
- A UI freeze while thousands of entries are written.
- Changing the playlist that is playing right now under the player's feet.

## Approaches considered

1. **Worker reads Engine, UI thread applies through the musicdb playlist API, with an identity table**
   (chosen). Reuses every existing safety rule of diskOS playlists (id allocation, stock index,
   no-duplicate rule) and the ratings worker, triggers and matching.
2. Write `.m3u` files to the card and use the existing importer. Rejected: it imports new files only,
   so changed and deleted lists would never follow, and it litters the card.
3. The worker writes `song.db` playlist tables itself. Rejected: bypasses the UI-thread rule and the
   stock-collision safety in `mdb_playlist_create`.

## Design

### What Kamil sees
- Library › Playlists lists each Engine playlist by its folder path: `DnB / Liquid / Sunday`
  (titles from the top folder down, joined with ` / `). A folder that holds tracks itself is also a
  playlist, named by its own path. Lists with no playable tracks are not shown.
- If an Engine name equals one of his own Disc playlists, the Engine one gets ` (Engine)` appended;
  two Engine lists with the same name get ` (2)`, ` (3)` in Engine id order.
- Opening an Engine playlist shows its songs and Play/Shuffle as usual. Its menu offers Export to SD
  only; Edit Name and Delete Playlist are not shown, and holding a song does not remove it. The
  Add to Playlist picker does not list Engine playlists.
- After a sync that changed any playlist, one toast: `Engine playlists updated`.

### Data on the Disc
New diskOS-owned table in `song.db`:
```
DISKOS_ENGINE_PLAYLISTS(
  ENGINE_UUID TEXT NOT NULL, ENGINE_LIST_ID INTEGER NOT NULL,   -- identity on the Engine side
  PID INTEGER NOT NULL,                                          -- the diskOS playlist
  NAME TEXT NOT NULL, HASH TEXT NOT NULL,                        -- what was last applied
  PRIMARY KEY(ENGINE_UUID, ENGINE_LIST_ID))
```
A diskOS playlist is "an Engine playlist" exactly when its PID is in this table.

### Reading (worker, in the sync pass, under the SD leases)
- After the ratings part of the pass, with the same gate and library uuid, read `Playlist` and
  `PlaylistEntity` in one read transaction. The Engine file is opened read-only for this part.
- Order each list by its `nextEntityId` chain. If the chain is broken (a cycle, a missing link, more
  than one head, or entries left over), order that list by entity id instead and log it.
- Skip entities whose `databaseUuid` differs from `Information.uuid`; map the rest to Disc paths with
  the same matching as ratings; drop entries with no match.
- Build the name from the ancestor titles. Trim each title; cut the full name to fit 159 bytes at a
  UTF-8 character boundary before adding any suffix room. Then apply the suffix rules above.
- HASH = a hash of the final name plus the ordered Disc paths.
- Result: a plan, not writes. For each Engine list: create, replace, rename or keep. For each row in
  `DISKOS_ENGINE_PLAYLISTS` whose Engine list is gone or now empty: delete. If the library uuid
  differs from the stored one, every stored Engine playlist of the old uuid is deleted.

### Applying (UI thread)
- The worker hands the plan to the UI thread through `UI_WAKE_RATINGS` (or a sibling topic).
- The UI applies it in small slices from a timer: at most one playlist create, replace or delete, or
  about 500 added entries, per tick. This keeps the UI responsive during the first import of ~12,900
  entries.
- Replace keeps the playlist's PID: a new `mdb_playlist_set_members(pid, ids, n)` in `ui/musicdb.c`
  removes the members and inserts the new ones in order in one transaction, reusing the insertion
  code of `mdb_playlist_add_ids`. A changed name goes through the existing rename path, so the stock
  index stays in step. An open playlist view, the export identity and any saved reference to the PID
  stay valid. (Builder's call.)
- Local playback is never affected: `ui_play_playlist` plays a copy in the reserved slot
  (`ui/main.c:2195`). While beaming, Cast plays a playlist's own rows (`cast_select_playlist`), so no
  playlist change is applied while the source is not local. A playlist whose view is open is applied
  after the view closes. Both stay pending (see Retry). (Builder's call.)
- Create and delete go through `mdb_playlist_create`, `mdb_playlist_add_ids` and
  `mdb_playlist_delete`. Each step updates `DISKOS_ENGINE_PLAYLISTS` in the same transaction where
  the API allows it.
- If any step fails, stop applying, keep the identity rows consistent with what exists, and log
  `engineplaylists: ` lines. The next pass rebuilds the plan from scratch.
- **Retry.** Playlists keep their own stamp in `DISKOS_ENGINE_META`: the `m.db` mtime and size, the
  Disc library fingerprint and the library uuid for which the whole plan was applied. A pass reads
  playlists whenever that stamp differs from the current state, even if the ratings part returned
  `ED_UNCHANGED`. The stamp is written only after the last step of a plan succeeds. A deferred,
  failed or interrupted apply therefore runs again on the next trigger (wake, card return, start-up,
  scan end). The first pass after installing this feature imports everything, because no stamp
  exists yet. (Builder's call, from the builder check.)

### Fail-closed rules
- Unknown schema, WAL file, missing columns or an unreadable Engine file: no playlist changes at all.
- Never delete a diskOS playlist that is not in `DISKOS_ENGINE_PLAYLISTS`.
- A playlist edited on the Disc through the stock FiiO UI is replaced again on the next change of
  its Engine list (Engine wins), never merged.

## First step: device checks before building
1. The stock player plays a 3,669-entry playlist from start to end, and shuffles it.
2. 170 playlists in Library › Playlists and in the stock index do not break either UI.
3. Time to add 3,669 entries with `mdb_playlist_add_ids` on the Disc, which sets the slice size.
If 1 or 2 fails, stop and redesign (for example, split big lists).

## Testing
- Host tests: chain ordering, including broken chains; name building with folders, trimming,
  truncation at 159 bytes on a UTF-8 boundary, and both suffix rules; plan decisions (create, keep,
  replace, rename, delete, uuid change, playing playlist deferred); reading from a fixture `m.db`
  with folders, a foreign `databaseUuid` and an unmatched track.
- Real-library check on a copy of Kamil's `m.db`, read-only: number of playlists, total matched
  entries, the two duplicate names resolved, the 7 foreign entries skipped.
- On the device: first import time, the UI stays responsive, a playlist changed on the Mixstream
  updates on the Disc, a deleted one disappears, and his own playlists are untouched.

## Repo rules
Same as the ratings design (`agents/AGENTS.md`): verify then claim, fail closed and log, minimal
patch (UI binary only), honest limits in the docs, GPL headers, no Engine data in the repo.

## Left to the builder
- Hash function, slice sizes after the device check, the plan's in-memory shape.
- Whether reading shares the ratings read transaction or opens a second read-only one.
