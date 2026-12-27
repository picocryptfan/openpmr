# The radio sends Hellschreiber (25 Dec 2026)

Branch `hell-send`, from `batch-12c` at 8e7682f23. Everything here was tested on a computer. Nothing has been keyed on a radio. NAVTEX, DSC and WeFax only listen, as before.

## What was built

| Item | What it does | Commit |
|---|---|---|
| Send | `pmr171_hell_glue.c`: Feld Hell from text, with three dots first and three dots and a space at the end, as fldigi does. The tone is 1000 Hz on USB and 2000 Hz on LSB, where the radio's own decoder listens | 5d65ddcd5 |
| Edges | A mark now rises over 2 ms on a near raised cosine (it was a 1 ms straight ramp). 2 ms is fldigi's default | 5d65ddcd5 |
| Link | TEXT_SEND target 5 with its TEXT_STATE, room for 255 characters, and bit 7 of the second capability word (`docs/protocol.md`) | 5d65ddcd5 |
| On the radio | A-CALL's mode setting gains HELL | 5d65ddcd5 |
| App | A send line on the Text modes page's Hell switch, shown only when the radio reports the bit. Stop clears target 5 too | 5d65ddcd5 |
| Manual, changelog | Chapters 3, 4, 5, 7 and 8, the tester guide, `tx-modes.md` | b9e37c449 |
| Tests | The level row in `test_digsend` and its own limits | 6fd9e7d1e, 35b7d77b3 |

## Where the brief and the code differ

The brief asks for "the same keys and text entry Olivia and PSK31 have" on the radio's own HELL page. Olivia has none on the radio: it sends only from the app. PSK31 has A-CALL and live typing on a USB keyboard. Hell got A-CALL's way in, where the text is typed on the keypad or a USB keyboard. There is no HELL page to send from, and live USB keyboard typing doesn't work in Hell.

## Level, heat and the window guard

One fixed level, like the other own sends. A mark is 1.037 of CW's amplitude at the same step; the mean over a text is 0.439, because the letters are mostly gaps. Past 500 Hz from the tone the whole chain is 39.8 dB down. The sender alone is 38.8 dB down, so the chain adds nothing. The heat hold counts keyed time whole, so it treats Hell as a steady carrier. That is on the safe side and needed no change. The guard that keeps a steady tone out of the 17 m and 12 m window gets Hell's tone, as it does for the other own sends.

## Refusals and stops

These refuse or end a send as they do Olivia's: TX lock, the TX range, the SWR trip, the TX timer, PTT, a key, a panel key, the dial, TUNE, a mode, source or sideband change, a lost link and Crypt. The receive-only image has no send in it and refuses target 5. Hell holds off while FT8, JS8 or WSPR is sending, and they hold off while Hell is.

## Tests

At 35b7d77b3, before the review: 0 failed in the 20 host tests that touch this, `test_digsend` whole (4548) among them, and fldigi's screen showed the text of the whole chain clearly at 1000 Hz. Of 55 broken copies, 55 were caught. One web test, a radio update's, failed once at a load of about 17 and passed alone. Not run: the app's cargo tests here (the review ran them: 120 passed); anything on the radio.

Expected values changed because target 5 now exists: `test_oproto`, `vectors.json`, `oproto.test.js` and `hub_tests.rs` use 6 as the target nobody has, and `test_settings` allows A-CALL mode 3. In `test_digsend`, Hell skips the check against each sender's level from before the own-gain change, since Hell was never sent then. The other senders keep it. **A reviewer should look at these.**

## Known limits

- The signs `[ \ ] ^ _ { | } ~` and the backtick go out as blanks: the font ends at Z.
- 255 characters take 1 min 45 s, longer than the TX timer's default of 60 s, which then ends the send.

## The review's mends (f230aae5f to 6a206d131)

| Finding | Mend | Commit |
|---|---|---|
| Panelsim didn't link | The stand-in, and a scene `acallhell` that starts A-CALL on HELL (6a206d131). `test_acall_glue` didn't link either, for the same reason: mended | ee531e483 |
| A long press of 1 to 4 | The keys down at a run's start don't end it until each is let go for 40 ms. Any new key ends it as it goes down | ee531e483 |
| Found beside it | On the A-CALL screen, a slot's key pressed to stop a HELL send stopped it, and its own event at the release then started a new run, by reading the code. That event is now taken, up to 0.3 s after the release | ee531e483 |
| Settings fixture | As at 8e7682f23 | 45b3f8b56 |
| A backup with HELL on an older radio | A choice past the radio's own list is left out and named, in every list row | 5f27fd59d |
| Help text | A-CALL's setting and its tile name Hell | ee531e483 |
| Accents | Olivia's and PSK31's sends turn each byte into a blank, so there was no rule to follow. In Hell a letter with an accent goes as its plain letter, anything else as one blank, by the same table on the radio and in the app. Olivia and PSK31 are unchanged | ee531e483 |
| Signs | fldigi's Feld Hell fonts have them, so `" # $ % & ; < > @` and `*` have our own drawings on the 5 x 7 grid, read back through our decoder | ee531e483 |

Checks at eea26dd3e: `test_hell`, `test_hell_glue` (390), `test_acall_text` (7904), `test_acall_glue` (305), `test_settings` (6447621), `test_uiapps` (68968), `test_decrx`, `test_dec_glue` (23): 0 failed. All web tests: 917 passed, 0 failed. `armsyn.sh` plain, dev and rx since f230aae5f: 12 files each, 0 with errors. Panelsim whole at 6a206d131: rc 0, 258/258 scenes pass. The older scene `acallrun` gives the simulator no model, so it shows a refusal, not a run; left as it was.

15 broken copies of these mends, all caught; one didn't compile at first and was made again. Not caught by a test: the old fixture line (proved by an empty diff against 8e7682f23) and the tile's text. Panelsim's missing stand-in was shown by the review's own failed build.

## Next

1. The build queue's `fwrx` line, then a second review of f230aae5f..6a206d131.
2. On the radio, at the lowest step: a short text on 40 m from the app and from A-CALL, read on another receiver. `mode_send.py` has no Hell row yet.
