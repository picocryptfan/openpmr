# settings-move-7 review

Reviewed main 68a33301..4e6e9ba2 and fork ca4e1b2f..15442d0e, diffs only. No build, no device.

## Findings

1. Fix soon (from UHSDR, now offered on the page and the link): `uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c:353` stores the CW threshold as `ConfigEntry_Int32_16`, and its reader casts to int16 (`:700`). Any threshold above 32767 (33000-50000, row 410 at `firmware/settings/settings.c:150`) reads back negative at the next boot, falls under the 1000 floor and returns to 32000. UHSDR's menu had the same range and the same loss. Fix: `ConfigEntry_UInt32_16` for that entry (`thresh` is uint32_t; 50000 fits the 16-bit slot).
2. Minor: `firmware/settings/settings.c:162`, "Digital decoding" says "Receive only." and has no TX flag, but its choice also picks the mode the link sends in (JS8, WSPR, Olivia; the Olivia pair's help says "and its sending"). A change while sending closes the runner and unkeys (`pmr171_ft8_glue.c:439-442`), so nothing wrong goes out. Fix: drop "Receive only." from the help. Whether to add ST_F_TX (refuse the change rather than unkey) is the coordinator's call.
3. Minor (also from UHSDR): `settings.c:39`/`:157`, choice 56 "no tone". In TX it makes 0 Hz, the same as off. In RX, `ui_driver.c:3313` treats any choice other than 0 as tone squelch on, so "no tone" turns tone squelch on at 0 Hz rather than acting like off. That it then mutes is a guess. Fix: name it for what it does, or cap the row and the store at 55.
4. Minor (test): `tools/panelsim/main/sim_main.c:298-301`. The CTCSS check reads `sim_subgen_hz`/`sim_subdet_hz` without resetting them first. If the setter's call were dropped, the old value would stay; that is 0 Hz from the loop above, so the check fails today, and settings-move-6's call count catches a dropped call too. Fix: set both to -1 before the two sets. The burst check (`:295`) fails if the clear is dropped: the flag is set to 1 just before, and the value always changes.

## Checked, no finding

- int32: every reader takes int32: `st_clamp`, `st_step` (v plus at most 500, no overflow), `st_text`, `st_desc`, `ua_menu_row_default`, the menu glue's `look`/`pr`/SET_VALUE/SET_STEP, menuwalk's `mw_kind`/`mw_check_value`/`mw_hash`, and panelsim. The wire already sent value, min, max and step as 32 bits (`oproto.c:203-219`, `:622-641`), so the format hasn't changed, `docs/protocol.md` needs no change and the web app is untouched. The only uint8 casts left are at `ui_menu.c:2310`, on five UHSDR rows whose ranges stay under 256.
- Moved rows: range, step and store id match UHSDR's cases and `ui_configuration.c`: 410, 523, 524, 667, 668, 540, 660, 661. Defaults stay in `ui_configuration.c`, unchanged. The choice names match the glue's pairs and the old menu. Each setter stores the value alone, as UHSDR's menu did. The FT8 glue sends mode changes to the link itself (`pmr171_ft8_glue.c:448`). The menu's OLIVIA BUSY/REFUSED text is gone; the report says so.
- The TX flag on the watchdog, the Olivia pair and the centre is right: changing the pair or the centre while sending makes Olivia stale and closes it (`pmr171_olivia_glue.c:129`, `pmr171_ft8_glue.c:442`).
- FM: the burst setter clears `tone_burst_active` and loads the mode. The CTCSS stubs keep the frequency. The tone table has 57 entries, so index 56 is in bounds.
- test_menuwalk: 669 is right. 668 is now a row, and no row uses 669.
- Room: since base 68a33301, master changes nothing under firmware, tools or web. The fork's pmr171 adds only the release name, test.4 to test.5, which is the same length. Bank 1 at 71,024 B and sectors 8-9 at 39,011 B still hold after the merge.
- For the coordinator: the main checkout's master is 12 commits ahead of origin and the fork's pmr171 3 ahead. The settings-move-6 and test.5 merges are not pushed.

Verdict: merge. Fix item 1 soon: a one-line fork change to a flaw that came from UHSDR. Nothing blocks the merge.
