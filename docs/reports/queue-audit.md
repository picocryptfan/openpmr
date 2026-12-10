# queue-audit: STATUS.md Queue, 16 entries, checked 10 Dec 2026 against master (docs against code, no build, no device)

Verdicts: done, partly, open, not known. "Job now" = doable with no device and nothing from the owner. The Queue's "Findings so far" line (12) is a pointer, not an item. Not changed: STATUS.md.

| # | Item | Verdict | Evidence | Job now |
|---|---|---|---|---|
| 1 | Channel store capacity | open | Reserve still there: `chanstore.h:36-37` (ext 16 B, 40 words reserved), no chanstore change since 9 Dec but the import fix fbc325f6; `chan-steps-review.md` note 5 | yes (refuse early or grow the ext room, host tests) |
| 2 | VHF/UHF and 6 m TX | partly | PA range removed (tx-vu, fork e15ba728); V/UHF drive refused while `PMR171_VU_CONFIRM` 0 (`txswitch.c:35-36`, `test_txswitch.c:520`); 6 m keyed on radio: no report found | no (a keyed read needs the owner) |
| 3 | Our own Hamlib support | open, held | no rigctld in `app/`, `web/`, `tools/`; `fill_meter = NULL` (`pmr171_cat_glue.c:782`); held by the owner 7 Dec | no (held until the radio's functions are back) |
| 4 | More flash room | partly | design done (`docs/flash-design.md`, 97bb41e0, pick A); packed store in 12-13 landed (store-v2 reports, store-16 merged ea8925e6, device rows in `store-16.md`). Image growth into 10-11 and the bank-2 rule: no commit found. B (14-15): not started | no (R2 needs a flash write on the radio) |
| 5 | App backs up the stock first | open | no stock-CAT reader in `app/src` or `web/*.js`; README says "in the works" | partly (design and a reader tested against `tools/catsim`; proof needs a stock-firmware radio) |
| 6 | Own bootloader | open, not scheduled | memory `own-bootloader`; only a design note in older reports | no (owner starts it) |
| 7 | Decoders come on with their mode | partly | done: 8564ed86 (`decoders-mode.md`: 523/540 on no page, `um_dial_rows`). Left: per-mode last frequency is RAM only (`decoders-mode.md` line 6: "lost at power off"), the owner asked "starts there next time"; the "No usual frequency" message hidden on FT8/JS8/WSPR screens (report's Gap found, fix not found) | yes (save the memory, show the pending message) |
| 8 | Time zone and seconds | partly | offset row 669 (`settings.c:370`, `st_local_hm` `:836`, eb93ff71); the strip clock already draws hh:mm:ss (`pmr171_mainview_glue.c:737-740`), no show-seconds setting, no daylight row (no match in `settings.c`). Whether the strip uses the zone: not known (`LocalTime` is called from `pmr171_uiapps_glue.c:2800`, no match in the main-view glue) | yes (daylight row, seconds setting, strip local time; host test, panelsim) |
| 9 | Hardware dump for other radios | done | `development/hw-dump/` (README, design, `hw_dump.py`, test); merge fb995185, move 2e72f70f, two device runs on our unit 32529c8c | no |
| 10 | USB updates | done (entry stale) | cable update from the app and `pmr171 fw update` on 6-7 Dec, stick install and back to stock V3.7.2 on 7 Dec (`README.md:36-37`); fork `pmr171_fwupdate_glue.c`, `web/dfu.js` | no (STATUS wording needs updating) |
| 11 | Mic key light | open, no job of its own | `key-light.md` traced the key LED (exp 1 bit 14); the mic button's supply not traced (`hardware-unknowns.md` 18, no row for it) | no |
| 12 | Owed from `image-review` | partly | VOX lockout changed (`vox.c:80-81`: only VOX off clears it, so an off-on inside one tick is missed by design); FM close retry still uncapped (`fmchip.c:300-304`); AUTO-SLEEP id 177 note: document only; fan on PG12 at first boot: not known if checked | yes (cap or alarm the FM close retry; note for the release text). The fan check needs the radio |
| 13 | Open: 145 NFM, mode byte, A/B, `watch-row`, hold clicking | not known | `watch-row.md` and `hold-trace.md` exist; no later report answers these; they need the radio | no |
| 14 | Owed: start B on Z | not known | no report names it; needs the owner's band change and a `diag` | no |
| 15 | Open: whether VHF FM audio comes from the BK4819 | open | `hardware-unknowns.md` row 16 (BK4819 count and role) not settled; 868ae4ef ran the count | no (device or a stock trace the owner picks) |
| 16 | Queue line "The one numbered list is `docs/roadmap.md`" | pointer | not an item | no |

Counts: done 2 (9, 10), partly 5 (2, 4, 7, 8, 12), open 5, not known 2 (13, 14), pointer 1 (16). The Queue has 16 lines counting the pointer at its foot and "Findings so far" (not numbered here).
Jobs doable now: 1 (store capacity), 7 (persist the mode frequency, show the message), 8 (daylight, seconds, strip zone), 12 (FM close retry), 5 (design and host reader only).
Stale text in STATUS.md: item 10 says the stick was "never run on the radio" (README:37 says it was, 7 Dec); item 2 should say V/UHF still refused by `PMR171_VU_CONFIRM`.
Next: the coordinator updates STATUS.md and picks jobs.
