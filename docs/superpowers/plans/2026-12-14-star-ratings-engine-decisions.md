# Star ratings: decisions made during execution

Copied from the execution ledger (git-ignored, deleted after the branch was finished). Plan: `docs/superpowers/plans/2026-12-14-star-ratings-engine.md`.

## Rulings (controller decisions, each with its cost if wrong)

- Ruling 1: ui/tests build compiles enginedb.c with -DED_TEST (added in Task 3 when the seams appear) — seams must not exist in the device build — cost if wrong: test-only globals in mq_ui.
- Ruling 2: stats.unmatched counts Engine rows with a resolvable path and no Disc match; stats.pulled counts Disc rows whose STARS changed (or were inserted) from Engine values — the real-data check (pulled==483, unmatched==0) depends on these — cost if wrong: a misleading log line.
- Ruling 3: Tasks 5 and 6 are glue/UI over tested logic; verified by host syntax check, check-theme, punctuation grep and the device checklist, not host tests — they need LVGL and SD leases — cost if wrong: bugs found later on the device.
- Ruling 4: Task 7 implementer does Steps 1, 2 and the docs commit; the controller does Step 3 (device_bash on Kamil's Mac) and the push; Steps 5–6 are Kamil's — subagents may lack the device tools — cost: none.
- Ruling 5: accept enginedb.c added to ui/Makefile APP_SRCS in Task 2 (needed for device link once musicdb.c calls ed_rating_*) — Task 5 must add only ratings.c — cost if wrong: none.
- Ruling 6: the ⚠️ lease item — song.db is /usr/data/fiio/db/song.db on internal flash, not the card, so mdb_rating_* need no sd_io/sd_write leases (same as mdb_record_play) — cost if wrong: none.
- Ruling 7: reviewer ⚠️ WAL — Kamil's m.db is rollback-journal (verified header 1/1). Task 4 opens Engine before backing up (a hot rollback journal is recovered by SQLite first); if `m.db-wal` exists and is non-empty after open, ed_sync refuses with ED_UNSUPPORTED and a log line (no checkpoint, no write) — cost if wrong: a WAL-mode library is never synced until supported deliberately.
- Ruling 8: accept BASE := Engine's current value when the guarded clear skips a row changed mid-pass (keeps the mid-pass change winning next pass) — spec intent: Mixstream changes win, Disc changes made later are not lost — cost if wrong: a mid-pass Disc change could be dropped.
- Ruling 9: accept persisting BASE NULL + pending for Disc ratings the new library lacks on uuid change — that's the spec's library-identity rule — cost: none.
- Ruling 10: accept the stricter WAL refusal (any m.db-wal file or WAL header, checked before sqlite3_open) — stricter fail-closed, Kamil's card is rollback-journal — cost if wrong: a library with a stale empty -wal is not synced until it's removed.
- Ruling 11 (concern 3, correctness): ED_UNCHANGED must also require an unchanged Disc library fingerprint (SELECT COUNT(*), MAX(ID) FROM SONG) and no pending row with UPDATED_AT newer than the last pass; pending rows that already failed to match against the same m.db and SONG don't force a full pass — otherwise new songs are never pulled and every wake reruns a full pass — cost if wrong: extra passes or a missed pull.
- Ruling 12 (concern 4): Task 5's ratings_set retries mdb_rating_set up to 3 times, 30 ms apart, before reporting failure (UI connection has busy_timeout 0, ui/musicdb.c:93; the worker's Disc commit is milliseconds) — cost if wrong: up to 90 ms UI stall on a busy DB.
- Ruling 13: plan hook placement was wrong; spec is binding ("at UI start once the card is local, whenever the card returns from USB export, shortly after a rating change"). Request syncs at the real sources: storage_resume_local (ui/main.c:1348), the storage_tick branch where sd_io_resume() succeeds (ui/main.c:1361, covers boot), wake_backlight (ui/main.c:158, retry trigger, cheap thanks to ED_UNCHANGED), scanner_poll's finished branch for any outcome; drop the hook inside library_poll_changes; never inside ui_library_check(). Toasts: add a ratings wake topic to ui/ui_wake.h, worker calls ui_notify(topic) outside g_mu after queuing, main loop calls ratings_poll_ui() on it (not from scanner_poll) — cost if wrong: extra cheap passes on wake.
- Ruling 14: the `enginedb: ` log-prefix constraint covers the enginedb module; the ratings glue logs with `ratings: ` (reviewer minor 2) — cost: none.
- Ruling 15: Important 2 is fixed in code, not by softening the docs — spec Goal 3 says Mixstream stars show on the Disc after the card comes back. After a pass that changed any Disc rating (pulled>0 || engine_won>0) the worker flags it and wakes UI_WAKE_RATINGS; ratings_poll_ui then calls a new npmenu_rating_changed() that invalidates the cached rating and refreshes the Rating row (not while the picker is open; the picker re-reads on open) — cost if wrong: one extra DB read per changed pass.
- Ruling 16: one fix wave covering Important 1-3 plus the fold-in doc/comment/test items listed in final-fixes.md; deferred: negative cache for persistent refusals, file-change counter in ED_UNCHANGED, libdjinterop 3.0.x fixture, backup pruning, CUE-when-is_cue_valid==0, log noise — cost if wrong: extra full passes on wake while a refusal persists.

## Deferred minor findings (not fixed on this branch)

- Task 2: minor (deferred): ed_rating_get returns raw STARS unclamped (enginedb.c:78).
- Task 2: minor (deferred): ed_rating_set can't distinguish BUSY from other errors (enginedb.c:95).
- Task 2: minor (deferred): no explicit PENDING 0->1 test / empty-path test.
- Task 2: minor (deferred): bind return codes unchecked in ed_rating_get/set (enginedb.c:105, set binds).
- Task 2: minor (deferred, pre-existing, out of scope): mdb_record_play silent on prepare failure (musicdb.c ~1841).
- Task 3: minor (deferred, PRIORITY for final review): fsync_dir failure only logged, ed_backup_ensure still returns ED_OK (fail-open) — enginedb.c backup tail.
- Task 3: minor (deferred): abort_fn polled once at EOF, can discard a complete copy.
- Task 3: minor (deferred, PRIORITY): no test for ED_BACKUP_FAILED path (e.g. diskOS is a regular file); no bad-uuid test.
- Task 3: minor (deferred): stat(bak)==0 accepts dir/zero-length as valid backup.
- Task 4: minor (deferred, PRIORITY): Disc BUSY after Engine COMMIT can later revert a newer Disc re-rate (take Disc BEGIN IMMEDIATE before Engine commit, or retry longer) — enginedb.c:806/:697.
- Task 4: minor (deferred): stored mtime/size taken after Engine close, no change check (enginedb.c:807-810).
- Task 4: minor (deferred, PRIORITY doc): enginedb.h:83-85 says refusal/error writes nothing to Engine; ED_BUSY/ED_ERROR can follow Engine COMMIT; hot-journal rollback writes m.db.
- Task 4: minor (deferred, note for Kamil): backup refusal (no space) blocks pulls too (enginedb.c:806, :631).
- Task 4: minor (deferred): tests missing for ACT_INSERT conflict path, abort_fn true in sync, corrupt pages with valid header, fallback stat timing.
- Task 4: minor (deferred): fallback stat() not cached per Disc row (enginedb.c:583).
- Task 5: minor (deferred): pthread_condattr_setclock unchecked (ratings.c:121) — spin risk if it fails.
- Task 5: minor (deferred): toast marked shown when queued; a second kind overwrites the first (ratings.c:55-58).
- Task 5: minor (deferred, device observation): ratings_set 60 ms retry budget vs disc_write commit time on MIPS.
- Task 5: minor (deferred, nit): commit message cites function name not file:line.
- Task 5: minor (deferred): stale comment ui/ratings.c:69 (refers to removed library_poll_changes hook).
- Task 6: minor (deferred): star vertices truncated, up-left bias (stars.c:27-28) — use lroundf.
- Task 6: minor (deferred, device check): possible AA seams in 10-triangle fan (stars.c:42-47).
- Task 6: minor (deferred): ratings_get -1 cached as 0 until track change (npmenus.c:75-80).
- Task 6: minor (deferred, PRIORITY UX): cached g_rating not refreshed when a sync pass pulls a new rating for the playing track (npmenus.c:75-80).
- Task 6: minor (deferred): ratings_set up to ~60 ms on UI thread (sanctioned by Ruling 12).
- Task 6: minor (deferred): no i18n table entries for new strings (fall back to English).
- Task 6: minor (deferred): rating_refusal() called twice; unreachable fallback (npmenus.c:191-192).
- Task 7: minor (deferred): docs "(Engine DJ 4.5 and 5.x)" overstates verification of 3.0.0-3.0.2.
- Task 7: minor (deferred): docs say the enginedb: log is the safeguard; stderr location on normal boot unverified (add "with Debug Mode").
- Task 7: minor (deferred): docs "unknown version" narrower than ED_UNSUPPORTED causes (-wal, layout, uuid).
- Task 7: minor (deferred): docs don't say rating works while Beaming.
- Task 7: minor (deferred): open picker keeps stale stars while g_rating updates underneath (tap on new value clears).

## Known residual (documented in ui/enginedb.h and docs/TOUR.md)

- If Engine's COMMIT succeeds and song.db's final steps then fail (a reader holding song.db for more than 2 s, or an I/O error), Engine keeps the new rating while the Disc row stays pending; the next pass settles on Engine's value, so a Disc re-rate made in between is replaced. Closing it fully would need BEGIN EXCLUSIVE on song.db (blocking every reader) or an intent record.

## Verification evidence

- Task 7: Step 3 real-library check by controller: PASS (pulled 483, unmatched 0; one-row write diff only rating+lastEditTime; other tables identical; integrity ok; read-only file -> ED_ERROR fail-closed). Evidence appended to task-7-report.md.
- Plan closing checks (controller): enginedb_test 46/46; syntax check of enginedb/ratings/stars/npmenus/musicdb/main/ui_wake OK; check-theme OK; punctuation grep clean.
- Real-library re-check at 240647d (controller, device SQLite flags -DSQLITE_DEFAULT_MEMSTATUS=0 -DSQLITE_OMIT_DEPRECATED added): pass1 pulled 483/unmatched 0 (0.21 s), pass2 ED_UNCHANGED, pass3 with song.db RESERVED by another process -> ED_BUSY written 0 and Engine byte-identical (fix 1 confirmed on real data), pass4 written 1, pass5 ED_UNCHANGED; one Track row differs only in rating+lastEditTime; other tables identical; integrity ok; backup identical to original.
