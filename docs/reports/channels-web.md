# Report: channels-web

Brief `docs/briefs/channels-web.md`, branch `channels-web` from master `2a3c37d`, Opus high, 30 calls. Host only: no fork, build or device. No merge needed (base is master).

## Items
- 1, the Channels view, `0df8b63`, `e077622` (styling): the memories section of `web/index.html` and `web/app.js` (ids `mem-*`, `mf-*`) is replaced by `#channels` (ids `ch-*`) over `OprotoChan`. One `readAll`; a table with edit in place (name, RX, TX, mode, TX and RX tone, TX and RX DCS, power, skip); select rows, then move up or down, insert empty, copy to a number, clear, bulk set (tones, power in W to the nearest level, mode, step, skip, TX off); show all or in use, band and mode filters, sort by number, name, RX, band or mode; Export CSV, Export for CHIRP (what CHIRP can't hold listed), Import CSV (ours or CHIRP's) into the table; Back up (JSON with model and CRC-32); Restore. Changed rows are marked and counted on the Write button. Every write, edits and restore alike, shows its plan (channel, before, after) first and writes only on "Write to the radio" with control. A link without capability bit 9 reads the memories over MEM and says the page can only export them as CSV: every edit, import, backup and restore control stays disabled. `web/channels.js` unchanged. Check: web smoke.
- 2, smoke check, `0df8b63`, `tools/web-smoke.js` in place of the old memories check: channels read (5 in use), an edit marks row 0 and the button reads "Write 1 change", a move of channel 1 down shows its name at 2, the plan shows, writing it gives "Wrote 3 channels." with no changed rows left, no console errors, then the focus is blurred.
- 3, roadmap 47 points here: `75c0f93`.

## Defaults chosen
- Import and bulk edits change the table only; nothing reaches the radio until the plan is accepted.
- Back up saves what the radio holds, not edits not yet written (the message says so). Restore is planned against what the radio holds and drops unwritten edits (its plan says so).
- Move up and down work on channel numbers whatever the sort. DMR ids, colour code, slot and call type are edited by CSV only, not in the table.
- `.button-like` had no style anywhere on the page; styled inside `#channels` only. `memories.js` stays: `channels.js` uses it for the 1.0 fallback.

## Findings
- The no-bit-9 path was not run in a browser: the demo always sets bit 9. Its read is `readAll`'s MEM fallback, covered by `web/test/channels.test.js`. Confidence medium.
- STYLE.md was not read (budget): the view's wording follows the page's own. Nothing published.

## On the radio over USB, once the fork glue lands (channels-ui item 5)
1. Connect: the status reads protocol 1.1, the Channels note offers Read channels.
2. Read channels: one CHAN_INFO_GET and one CHAN_READ; the table shows the store's count of channels with the stock channels in use.
3. Edit a name, move a channel, Write: the plan lists them; with control they are written by CHAN_SET, and a second read shows the same.
4. Back up, clear a channel, Restore the file: the plan lists the one add, and writing it brings the channel back.
5. On firmware without bit 9 the note says CSV export only, and the read uses MEM.

## Final checks
- Code last changed in `e077622`; later commits are docs only. `make -C firmware check test` exit 0, 0 failures, and pytest 32 passed, on `75c0f93`. `node --test web/test/` 25 passed, 0 failed, on `59353b4`.
- Web smoke on `59353b4`: the first two runs failed (19 and 20 checks, from the early steps; output not kept) while the load average was 14 to 17 from another job's build; the next three runs all passed. Earlier, all passed on `0df8b63` and `e077622`. Read as timing under load, not the view: confidence medium. If it recurs, the smoke's fixed waits (800 ms page load, 1200 ms connect) are the place to look.

## Next
- Owner: try the view with the demo (Connect to demo, ask and accept control, Read channels). Then channels-ui item 5, the fork glue.
