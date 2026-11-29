# cw-text: typed CW, presets, QRSS, Koch and RTTY's encoder (report)

Brief: `docs/briefs/cw-text.md`. Branch `cw-text`, based on master 0d88318. Host only, no fork change, no device.

## Commits and tests

1. c9a2443 `firmware/cwtext/cwtext.{h,c}`: text to key-down and key-up events. Each edge's time follows from when the send began, so the tick rate only sets how late an edge is seen (a 7 ms tick sees every edge at most 6 ms late, with no drift). It covers WPM with Farnsworth (letters at wpm, the time per word stretched to the overall speed and shared 3:4 between letter and word gaps), the ITU letters, figures and punctuation plus `! & _ " $ @`, prosigns written `<AR>`, `<SK>`, `<BT>` (any letters inside `<>` run together), unknown characters skipped and counted, a 256-byte all-or-nothing queue, cancel (key up at once), presets with `{CALL}` `{GRID}` `{UTC}` `{NR}`, QRSS and DFCW at 1 to 120 s, the Koch generator (xorshift32, seeded) and grading. Tests in `firmware/test/test_cwtext.c` check each character at 20 and 12 wpm and at 20/10 Farnsworth, PARIS at 3000 ms, prosigns (`<AR>` keys the same as `+`), an unknown character, cancel mid-dah, the queue across messages, field expansion and the serial, QRSS and DFCW at 3 s and 60 s, Koch repeating with its seed and a fixed vector, and grading.
2. c9a2443 `firmware/cwtext/ita2.{h,c}`: ITA2 with LTRS/FIGS shifts, unshift on space as a setting, a new line as CR LF, unknown characters skipped. Tested both ways against a decoder written in the test. A mismatched unshift setting gives "1 W" for "1 2", which shows why the setting has to match the receiver.
3. 12a1775, bb1c43a: the web app. `web/cw.js` holds the same timing, Koch vector and grading as the C module. The CW view shows the decoder's TEXT (source 1). It has a text box with Send, the queue with Clear, four preset buttons (CQ, Report, Locator, 73) filled from CW settings (callsign, grid, next serial, wpm, Farnsworth, sidetone), and the Koch trainer (Web Audio sidetone with 5 ms edges, 10 groups of 5, per-character grades, progress in localStorage, next lesson at 90%). The demo radio now has TEXT and TEXT_SEND: it keys one letter at a time at the page's speed and echoes the text in upper case. It drops its queue when control ends, as §6.4 says. `Session.textSend` needs control. `web/test/cw.test.js` covers timing, Koch and grading against the C vector, presets and the serial, and a session where listen-only sends nothing. With control, it covers send and echo, clear mid-send (the radio finishes at most two words), and control given back dropping the demo's queue. The smoke test has a new CW check (it blurs after the click and polls up to 4 s).
4. 751b010: roadmap 36-38, the five CW coverage rows and `web/README.md` (file list, a CW section, tests) now point here.

Checks on bb1c43a (751b010 is docs only):
- `make -C firmware check test`: all passed, exit 0. si5351 and flash store were skipped because the worktree has no `uhsdr/`.
- `make hamlib`: 33 of 33.
- pytest: 30 passed.
- `node --test web/test/`: 16 of 16.
- `web-smoke.js`: all passed.

## Sizes

- `firmware/cwtext` on the M7 at -Os (`make -C firmware cwtext-size`): 2303 B text for cwtext and 310 B for ita2, 0 B data. One `struct cwt_sender` is 296 B of RAM. `cwt_send_preset` takes a 257-byte buffer on the stack (stack use not measured).
- The page (web/ without tests and README) grew from 78,522 B to 96,591 B (+18,069 B, of which `cw.js` is 7,030 B).

## Defaults I chose

- Fields go in braces, because `<>` is taken by prosigns. Unknown `{...}` is sent as written. `{NR}` has at least 3 digits and steps only after a message that used it.
- DFCW has no gaps inside a letter, as the brief asks, a dot's gap after a letter and 3 dots after a word. A run of the same element merges ("S" is one 3-dot tone). If on-air practice wants a short gap there, it's a one-line change in `cwt_times`. I'm not sure which convention is usual.
- Grading compares groups in order and characters by position: a dropped character costs the rest of its group. It needs no allocation; an alignment would need about 80 KB for 200 characters.
- Koch order: K M R S U A P T L O W I . N J E F 0 Y , V G 5 / Q 9 Z H 3 8 B ? 4 2 7 C 1 D 6 X. Lesson n uses the first n + 1 characters.
- ITA2 figures are the international set. The national places (F, G, H), WRU and bell are left out.

## Stopping a send (the question)

TEXT_SEND has no cancel and no keep-alive. What the page does now, with no protocol change: it keeps the queue itself and hands the radio one word at a time, the next once the current word is 80% sent by the page's speed setting. Clear stops the send after at most two words. A dropped link or BYE ends control, and §6.4 already clears the radio's queue then; the demo does the same. The weak point is that the page paces by its own wpm, because STATE carries no keyer speed. If the keyer is more than 20% slower, words pile up on the radio. My recommendation for protocol 1.1: TEXT_SEND flags bit 1 "clear the queue first", which with empty text is a cancel within one tick (`cwt_cancel`), plus the keyer speed in STATE or a TEXT_STATE reply with the queue's length. `docs/protocol.md` is left as it is.

## What the fork glue needs

- Feed: call `cwt_step` once per audio block in `CwGen_Process` (UHSDR's keyer runs at about 1500 blocks a second: `dit_time = 1800/wpm` blocks). Drive the straight-key path in `CwGen_ProcessStraightKey` the way CAT keying does (`CatDriver_CWKeyPressed`): `down` starts the rising edge and up lets the break timer run, so the shaping and `RadioManagement_Request_TxOn` and the TX check stay UHSDR's. Prefer this over UHSDR's own text path (`DigiModes_TxBufferPutChar`, `CwGen_SenderBusy`) because of Farnsworth, prosigns, QRSS and DFCW. On abort, call `CwGen_AbortSending` and `cwt_cancel` together. DFCW's tone 1 needs a small sidetone/DDS offset (a few Hz) in the glue.
- TEXT_SEND target 1: `cwt_append`. Clear the queue on control end. When the queue is full, answer ERROR busy.
- A USB keyboard on the USB-A host port, as the stock does: keys into `cwt_append`, F-keys to presets, Esc to `cwt_cancel`. Settings for call, grid and serial are on the radio.
- Screen: the queue and "sending" on the CW panel, next to the decoder line. The RTTY glue feeds `ita2_encode` output to UHSDR's RTTY TX at 45.45 Bd.

## What you can try now

1. Open `web/index.html` and leave the radio disconnected. Under Koch trainer, choose lesson 1, press Play lesson, type what you hear and press Grade.
2. Press Try the demo, then Ask for control and accept on the demo screen. Set your callsign under CW settings, type in the CW box or press CQ, and watch the text come back in the box above. Press Clear queue during a long message.

## Docs made out of date

None known. `docs/protocol.md` is unchanged, as the brief asked.

## Next

The coordinator merges `cw-text` and asks you to try the trainer. The keyer glue goes in the building lane. Then come the protocol 1.1 cancel flag and the keyer speed in STATE.
