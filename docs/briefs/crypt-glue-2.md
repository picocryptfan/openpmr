# crypt-glue-2: the web half, then build and fix the crypt glue, then the status bar

Agent: pmr171-dev, Opus high (key handling and what goes on air). Call budget 44, hard: about 4 for reading, 9 for item 1, 14 for item 2, 8 for item 3, 4 for item 4, the last 5 for the report. Items in this order (item 1 needs no build lock, so it comes first). Stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 05:41 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/crypt-glue`, branch `crypt-glue` in main (2cc3c7f) and the fork (`uhsdr/`, b2ccd818). The coordinator merged tuner-4 (with tuner-glue) into both: the tuner took config ids 566-618, so the crypt ids are now 619-623 and `EEPROM_FIRST_UNUSED` 624 (`ui_configuration.h`); the menu rows keep both. Read `docs/reports/crypt-glue.md` (all, its Next is this job) and `docs/briefs/crypt-glue.md`'s Leave alone and Checks: they hold for this job. Search, don't read whole files.

## What to do

1. **Web** (no lock needed): `web/link.js` sends TIME_SET (0xA6) after HELLO and every 30 s when the radio has cap bit 20, with half its last PING round trip; `web/oproto.js` decodes HOP_STATE (0xA4); the app's status line shows CRYPT_STATE and HOP_STATE in plain words ("Crypt on, key 3F2A, OWN 12", "Hop: synced, GPS"). A `web/test/` case for each; `node --test web/test/` passes. `docs/protocol.md`: cap bit 20 is set on the radio and what it promises, in the same words as the other bits.
2. **Build and fix:** `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (the lock rule below), fix what they report the way the other glue files do (PMR-171 includes inside `#ifdef PMR171_BOARD`, no `<stdbool.h>` in fork headers), no new warning in changed files; `tools/check-pmr171-layout.sh` on each ELF and both images' free bytes in bank 1. Check the config store has room for ids up to 623 (search where `EEPROM_FIRST_UNUSED` is checked). Host tests by name after each fix (`test_cryptlink`, `run-cryptdata run-hopsync`, `test_oproto`).
3. **Status bar:** the lock with the key id when Crypt is on, and the receive line ("sealed 3F2A, OWN 12", "key not held", the failed-tag count), as `docs/screen-mockup.html` draws it (search "lock"); if it has no place, the smallest change, and say so. Panelsim `check.py`: every scene passes but the keys three if master still fails them, no covers; a scene with Crypt on if `check.py`'s scene list allows it.
4. **If calls remain:** chat over many frames (`cryptdata_chat_seal`): a send queue in the APRS glue, or say in Next what it needs.

## The build lock

The coordinator's merge check 20 holds the lock from about 05:30 UTC, for about 35 minutes. Do item 1 first. Then `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command as the first build, once; if it times out, don't wait again: commit, push, and hand back with item 2 and 3's commands listed as not run. Each check in the foreground with a `timeout` above its length (panelsim 590 s).

## Report

Rewrite `docs/reports/crypt-glue.md` in place, at most 25 lines: both jobs' items with commits and tests (by name, with counts), what refuses a send and how the sender hears it, the settings' ids (619-623), the time sources in order, the status bar change, free flash bytes of both images, Next (the hop glue; the on-air check with the owner there, Waiting on me 22). Branches pushed (the fork first). Hand back at most 4 lines.
