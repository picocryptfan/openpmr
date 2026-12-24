# test11-known-2: two more known bugs of test.11 in the public text

Branch of PR #59 (draft). Text commit: `4c70f258` (README.md known bugs, docs/public/release-notes-test11.md known issues). Docs only; no build, no tests, no radio.

## What was added
Both bullets sit after the Power meter scale SWR bullet, with the TX marker, in both files.

1. A recalled channel can come up in the wrong mode. Sources: #98 and its report `chan-recall-mode.md` (recall set the mode before the frequency; the LSB/USB auto-select judged the side by the old dial and could refuse the saved mode; a TX on the channel went out in the old mode; same order in leaving the channels and the memory scan; "test.11 has the same fault", checked against the tag). Not fixed: #98 and #108 are open.
2. Holding keys 1 to 4 on the app's front panel starts an A-CALL slot. Sources: #81's review and report `app-panel-model.md` (a long press on 1 to 4 starts that slot, `UK_A_AUTOCALL`; with the radio in CW, RTTY or PSK31 and the slot on with a text it sends, after A-CALL's own TX check) and test.11's `web/settings-ui.js` (holding a panel button half a second holds the key). Not fixed: #81 (keys 1 to 4 short press only) and #99 are open.

## Where the brief and the sources differ
- Bug 2: the brief says a hold can start a slot "if the app loses track of the release". No source says that. #81's review says a long press on 1 to 4 starts the slot, and in test.11 any half-second hold of the button sends one, release or not. #99 (the hold's release when the page is hidden, capture lost, control lost) is about other keys; for 1 to 4, #81's short-press-only change is the fix. I left the "loses track" condition out and wrote the hold itself. The "short presses" advice is #81's own rule.
- Bug 1: the example (7.1 MHz LSB from 2 m FM) is from the brief and matches #98's test list ("7.1 LSB from 145 FM"); the report says all 12 checks fail on master's glue but not what each one got, so the text says "can come up in FM". #98's report says the fault was found by reading the code (no radio); the text says so.
- Not added: #108's other points (UP, DOWN and the knob could change the channel while keyed, a band scan through an FM priority channel, the saved VFO losing its DIGI codec, the CW shift moving the dial). They are on master too and aren't in the goal; a coordinator decision whether they belong in the known bugs.

## GitHub release body text (for the coordinator; the release is untouched)

Add to the known issues:

- A recalled channel can come up in the wrong mode. Recalling a channel sets its mode before its frequency, and the LSB/USB auto-select then judges the side by the old dial, so it can refuse the saved mode and leave the old one on. For example, a 7.1 MHz LSB channel can come up in FM when you recall it from 2 m. A key-up on that channel goes out in whatever mode is on. This is from reading the code and the host tests; I haven't seen it on a radio. Not fixed in test.11. Until it is, check the mode on the screen after you recall a channel, before you key.
- Holding keys 1 to 4 on the app's front panel (the button held for half a second) sends a long press, and a long press on one of those keys starts that A-CALL slot. With the radio in CW, RTTY or PSK31 and the slot on with a text, it sends, after A-CALL's own TX check. Not fixed in test.11. Until it is, use short presses on keys 1 to 4 in the app.

## Next
PR comment on #59 with the commit; the coordinator applies the release text and decides on #108's other points.
