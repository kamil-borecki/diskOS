# Star ratings on the Disc, shared with Engine DJ

Status: for approval · 2026-12-14 · kamil-borecki/diskOS, branch `star-ratings` (base diskOS 1.2.3)

## Intent

Kamil listens to music on the FiiO Snowsky Disc and DJs on a Numark Mixstream Pro (Engine DJ OS).
He plugs the Disc straight into the Mixstream over USB, so the Mixstream uses the Disc's SD card as
its drive and keeps its Engine library on that card. He wants to give tracks 1–5 stars on the Disc
while listening, and see those stars in the Mixstream's library when he plays, so picking tracks for
a set happens while listening, not later at a computer.

## Facts this design rests on

- Engine DJ keeps star ratings only in its own SQLite database. It does not read rating tags
  (ID3 POPM, Vorbis RATING) from files (Engine DJ 5.0 star-rating FAQ; Engine community threads).
  Writing tags is therefore useless for this goal.
- Engine DJ 5.0 (May 2026) added on-device star ratings to all Engine hardware, Mixstream Pro
  included. Ratings set on the hardware are saved to the database on the drive in use, which here
  is the Disc's card.
- The drive's database is `<card>/Engine Library/Database2/m.db`. Current Engine (4.5, 5.x) uses
  schema 3.0.x; 2.x schemas have the same `Track.path` and `Track.rating` columns
  (libdjinterop `src/djinterop/engine/schema/schema_3_0_2.cpp`).
- `Track.rating` is an INTEGER; Engine stores whole stars as 0, 20, 40, 60, 80, 100.
  `Track.path` is relative to the `Engine Library` folder (e.g. `../Music/A/b.flac`) and is UNIQUE.

### Verified on Kamil's card (`m.db` copy, 2026-12-14, read-only)

- Schema **3.0.3** (`Information` row: major 3, minor 0, patch 3), newer than libdjinterop's latest
  (3.0.2). `Track` has exactly the 3.0.2 columns; the only new table is
  `OfflineStreamingMetadata` (Beatport offline data). The `rating` timestamp trigger is present
  and identical to 3.0.2.
- Rollback journal, not WAL (file header bytes 18/19 = 1/1). Page size 4096, 341 MB.
- 14,858 tracks. Unrated is `0`; there are no NULL ratings. 483 tracks are already rated on the
  Mixstream (465 × 5★, 5 × 4★, 11 × 3★, 2 × 1★).
- 54 rows have `path` NULL: Beatport LINK streaming tracks. They are skipped.
- Every other `path` starts with exactly one `../` followed by a folder at the card root
  (`../MUZYKA/…`, `../muzyka/…`, `../papaj/…`, `../Sessions/…`), so `../X` maps to `/tmp/sdcard/X`.
  No absolute paths, backslashes, `./` or `//`.
- The same folder appears as both `MUZYKA` and `muzyka`, and 110 `filename` values differ from
  the path's last part only in letter case. Engine kept the case it was given; the card's file
  system ignores case. No two rows name the same file case-insensitively.
- All 857 non-ASCII paths are NFC; no Unicode normalisation is needed.
- 856 groups of rows share the same file name and size (the same track in different folders), and
  182 rows have `fileBytes` 0 or NULL, so the name+size fallback often cannot decide.
- `lastEditTime` is an INTEGER of Unix seconds.
- Schema 3.0.x has a trigger `trigger_after_update_only_Track_timestamp`: updating `rating` sets
  `lastEditTime = strftime('%s')`, using the clock of whoever writes. Plain SQL, no custom functions.
- Engine's third-party guidance: do not change the schema; do not write while Engine has the
  database open. Here the card is either in the Disc or in the Mixstream, never both.
- diskOS on the card at `/tmp/sdcard` (`ui/scanner.c` SCAN_ROOT). All card writes go through
  `sd_write_begin()/sd_write_end()` and card handles through `sd_io_begin()/sd_io_end()`
  (`ui/main.c:1212`, `ui/sdio.h`); both refuse while the card is exported over USB.
  `ui/artstore.c` already runs SQLite on the card with `journal_mode=DELETE; synchronous=FULL`.
- diskOS keeps its own tables in the internal `/usr/data/fiio/db/song.db`, keyed by file path,
  which survive rescans and the stock DB rebuild (`PLAY_STATS`, `BOOK_PROGRESS`, `ui/musicdb.c:104`).
- Vendored SQLite is 3.46.1 (`ui/sqlite3.h`).
- UI fonts do not contain ★ (U+2605); e.g. `ui/font_bauh_ui_20.c` covers Latin ranges only.
- diskOS has no Polish UI; new strings are English, untranslated strings fall back to English.

## Goals

1. Rate the current track 0–5 whole stars from the Now Playing Options panel.
2. The rating appears in Engine on the Mixstream when the Disc is next plugged in, with no computer.
3. Stars set on the Mixstream show on the Disc after the card comes back.
4. Ratings for tracks Engine does not know yet are kept and delivered once Engine knows them.
5. Never damage the Engine library. When in doubt, do not write.

## Non-goals

- Writing rating tags into audio files.
- Creating Engine `Track` rows. Only rows Engine itself created are updated.
- Half stars, Song Info display, "rated" library views or smart lists (possible later).
- Ratings for CUE/ISO sub-tracks (Engine rates files, not sub-tracks).
- Engine DJ Desktop on a computer. Kamil does not use it; the card goes straight into the Mixstream.
- Upstreaming to b0hemia/diskOS (the fork should stay clean enough that a PR stays possible).

## Anti-goals (failure even if it "works")

- A corrupted or Engine-rejected `m.db`, or lost cues/beatgrids/playlists.
- Silently overwriting a rating Kamil set on the Mixstream with an older one from the Disc.
- Card I/O on the UI thread that makes the interface stutter.
- Any write while the card is exported to the Mixstream or a computer.

## Approaches considered

1. **Disc writes ratings straight into Engine's database on its own card** (chosen). No computer
   in the loop, two-way, single source of truth. Cost: the Disc writes into another program's
   database, so it needs strict safety gates.
2. Disc only collects ratings and exports a file; a Mac script writes them into Engine. Safer for
   the database, but needs the Disc plugged into a Mac before every gig, which contradicts how
   Kamil uses it. Rejected.
3. Write rating tags into the files. Engine never reads them. Rejected.

Kamil picked approach 1.

## Design

### What Kamil sees

- Now Playing › Options gets a row under "Add to Favourites": **Rating** with the current stars
  drawn on the right (empty outlines when unrated).
- Tapping it opens a small picker with five stars. Tapping star N sets N; tapping the star equal to
  the current rating clears it. The picker closes and a toast confirms ("Rated 4 stars" /
  "Rating cleared").
- Disabled (dimmed, toast says why) when there is no local file: nothing playing, AirPlay
  receiving, or a CUE/ISO sub-track. Casting (Beam) is allowed: the rating is about the local file.
- No messages about Engine unless something is wrong. If the Engine library is a version diskOS
  does not support, one toast per card session: "Engine library not supported — ratings kept on
  the Disc".
- Stars are drawn, not typed (fonts lack ★), and follow the active theme's colours
  (`docs/DESIGN_SYSTEM.md`).

### Data on the Disc

New diskOS-owned table in `song.db`, created like `PLAY_STATS`:

```
DISKOS_RATINGS(
  PATH        TEXT PRIMARY KEY,   -- absolute path as in SONG.PATH (/tmp/sdcard/...)
  STARS       INTEGER NOT NULL,   -- 0..5, what the Disc shows
  BASE        INTEGER,            -- Engine's stars last seen for this file; NULL = file unknown to Engine
  PENDING     INTEGER NOT NULL DEFAULT 0,  -- 1 = changed on the Disc, not yet in Engine
  UPDATED_AT  INTEGER NOT NULL)   -- unix time of the last change on either side
```

The UI reads and writes only this table (internal flash), never the card.

### Sync pass (background worker, never the UI thread)

Runs: at UI start once the card is local, whenever the card returns from USB export (where
`ui_library_check()` already runs), and shortly after a rating change (debounced ~2 s).
One pass:

1. `sd_io_begin()` + `sd_write_begin()`; if either refuses, stop (retry on the next trigger).
2. If `/tmp/sdcard/Engine Library/Database2/m.db` is absent, stop. Ratings stay pending.
3. Open it read-write, `busy_timeout` short. Do not change `journal_mode`; if a `-wal` file
   exists SQLite handles it.
4. **Gate (fail closed):** the `Information` schema version must be on an explicit list of
   versions checked against a real database or libdjinterop's schema: 3.0.0, 3.0.1 and 3.0.2
   (libdjinterop) and 3.0.3 (Kamil's card). `Track` must
   also have `id`, `path`, `filename`, `fileBytes`, `rating`. Anything else → close, mark
   unsupported for this card session, toast once, stop. (Builder's call, following the repo
   rule in `agents/AGENTS.md` to map known versions and refuse unknown ones. Trade-off: a
   Mixstream firmware update with a new schema pauses syncing, ratings stay pending on the Disc,
   until the list is extended.)
5. **Backup once per library:** if `Engine Library/Database2/diskOS/m.db.<Information.uuid>.bak`
   does not exist, copy `m.db` there (SQLite backup API or file copy with the DB closed) before
   the first write ever. If the backup fails (space, I/O), do not write; stop. Kamil's `m.db` is
   about 300 MB (waveforms, beatgrids and cues live in it), so check free space (size plus a
   margin) before copying, copy in the background, and let a USB export or shutdown interrupt the
   copy cleanly: delete the partial file and retry on the next pass.
6. **Pull:** read `id, path, filename, fileBytes, rating` for all tracks. Map each `path` to an
   absolute card path by resolving it against `/tmp/sdcard/Engine Library/` (`../X` →
   `/tmp/sdcard/X`); skip rows with a NULL `path`. Match to `DISKOS_RATINGS`/`SONG` rows by path
   compared **case-insensitively**, as the card's file system does: fold ASCII, Latin-1 and
   Latin Extended-A (which covers Polish letters) and compare everything else byte for byte. If
   there is no path match, fall back to the same file name (case-insensitive) **and** the same
   non-zero `fileBytes`, only when exactly one Engine row and one Disc file qualify. Unmatched
   Engine tracks are ignored.
   **Library identity:** the `Information.uuid` last synced is kept in `DISKOS_META`. If the
   card's uuid differs (Engine recreated its library, or another card), every `BASE` is treated
   as NULL and every row with `STARS > 0` as pending before merging. Disc ratings are then never
   wiped by a fresh library's zeros, and are written only where the new library has the track
   unrated. Builder's call.
7. **Merge per matched track** (`E` = Engine stars = rating/20):
   - Not pending on the Disc: set `STARS = E`, `BASE = E` (insert a row only if `E > 0`).
   - Pending and `BASE` is NULL (Engine did not know the file when Kamil rated it): write the
     Disc's stars only if `E == 0`; otherwise Engine wins (Kamil rated it on the Mixstream).
   - Pending and `E == BASE`: Engine unchanged since last seen → write the Disc's stars.
   - Pending and `E != BASE`: changed on the Mixstream since → Engine wins, drop the Disc change.
   - After a write or an "Engine wins": `PENDING = 0`, `BASE = STARS`.
8. Writes: one transaction for the whole pass, `UPDATE Track SET rating = ?stars*20 WHERE id = ?`
   only where the value changes. Engine's own trigger updates `lastEditTime`.
9. Commit, close, `sd_write_end()`, `sd_io_end()`. The Engine DB is never kept open between
   passes, so a USB export is never held up for long.

Clearing a rating writes `0`, which is how Engine marks unrated (verified on Kamil's card).

The first pass on Kamil's card pulls his 483 existing Mixstream ratings onto the Disc.

### Code shape

- `ui/enginedb.{c,h}`: Engine path resolution, gate, pull, merge decision, writes. Pure logic
  (merge rules, path resolution, matching) in functions that take plain data so they compile and
  run on the host.
- `ui/musicdb.c`: `DISKOS_RATINGS` creation plus `mdb_rating_get(path)`, `mdb_rating_set(path, stars)`.
- `ui/npmenus.c`: the Rating row and picker, following the Favourites row pattern.
- The worker and its triggers hook into the existing storage resume / library-check path in
  `ui/main.c`.
- `docs/TOUR.md` / README: a short "Ratings and Engine DJ" note with the limits below.

### Repo rules applied (`agents/AGENTS.md`, `CONTRIBUTING.md`)

- **Verify, do not guess.** Every claim about Engine's database is checked against libdjinterop's
  schema and Kamil's real `m.db` before code depends on it; anything not yet checked is listed as
  unverified (Known limits). Device behaviour is confirmed on the Disc, not assumed.
- **Explicit mappings, refuse unknown.** The schema gate is an explicit list of verified Engine
  schema versions; an unknown version is refused, as firmware command tags are.
- **Fail closed, log loudly.** No backup, unknown schema, card not local, any SQLite error →
  no write. Every refusal and failure is logged with its reason to stderr, in the style of the
  m3u import messages (`ui/musicdb.c:3295`). It is visible in `/usr/data/diskos_boot.log` when
  `mq_ui` is launched as in `docs/DEV_WORKFLOW.md`; where stderr goes on a normal boot through
  `src/launcher/diskos_launch.c` is unverified.
  E/F error codes stay reserved for the installer; this feature touches only `mq_ui`.
- **Minimal patch.** Only the UI binary changes; no image builder, boot hook, flasher or SPL
  changes, so no reflash is needed to try it (`docs/DEV_WORKFLOW.md`).
- **Honest limitations.** User docs state the limits below plainly.
- **Cite file:line** in commit messages and summaries of what changed.
- **Licensing.** New files carry `SPDX-License-Identifier: GPL-3.0-or-later`. No Engine code or
  databases are committed; test fixtures are generated from libdjinterop's schema SQL (LGPL),
  never from Kamil's `m.db`, which stays off the repo.
- Commits are signed off (`git commit -s`) by Kamil if the work is ever offered upstream.

## Testing

- Host-side tests (plain gcc, no device) for `enginedb`: path resolution (`../` handling, odd
  characters), matching fallback, every merge branch, gate refusal, and a full pass against a
  fixture `m.db` built from libdjinterop's 3.0.2 schema SQL, then against a copy of Kamil's real
  `m.db` (checking that cues, loops and playlists are byte-identical after the pass).
- On the device (Kamil, via the `docs/DEV_WORKFLOW.md` SSH loop): rate → plug into the Mixstream →
  stars visible; rate on the Mixstream → unplug → stars visible on the Disc; unplug the card
  mid-session.

## Known limits and risks

- Only tracks Engine already has on that card get stars in Engine. A new track gets its Disc
  rating after it has been loaded on the Mixstream once and the card has come back to the Disc.
- The Disc's clock stamps `lastEditTime` via Engine's trigger. A wrong Disc clock gives a wrong
  timestamp; Engine Desktop's drive sync may use it.
- Engine could change its schema in a later release; the gate then stops writes instead of
  guessing, and ratings stay on the Disc.
- Verified on one card only. Another card, or Engine 3.0.0–3.0.2 libraries, may differ in ways
  this card does not show; the gate and the logs are the guard.
- Kamil does not use Engine DJ Desktop: every track in the card's Engine library was added on the
  Mixstream from his own folders, so Engine paths point at the files the Disc plays and Engine
  keeps no copies on the card. As a guard, matching ignores any Disc file under
  `Engine Library/` (the scanner skips only dot-names, `ui/scanner.c:2166`).
- Kamil's real `m.db` was checked read-only on his Mac (see "Verified on Kamil's card"). Tests
  run on copies of it there or locally; the file never enters the repo.

## Left to the builder

- Picker layout and star drawing, within the design system.
- Worker threading and debounce details, following existing diskOS worker patterns.
- How the host tests are wired (a Makefile target under `ui/` is fine).
- Backup copy mechanism, as long as it completes before the first write and fails closed.
