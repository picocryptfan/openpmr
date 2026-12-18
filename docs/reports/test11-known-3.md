# test11-known-3: one more known bug of test.11 in the public text

Branch of PR #59 (draft). Text commit: see the PR comment (README.md known bugs, docs/public/release-notes-test11.md known issues). Docs only; no build, no tests, no radio.

## What was added
One bullet, after the keys 1 to 4 bullet, with the TX marker, in both files: while keyed, turning the knob or pressing UP or DOWN on the channels changes the channel, and the radio retunes to it, frequency and mode, on the air. Advice: don't turn the knob or press UP or DOWN while keyed.

## Sources
- #108 (`chan-recall-2`) and its report `chan-recall-2.md`, item 1: "UP, DOWN and the knob while keyed. `act()` now holds a recall, a channel entry or a VFO restore while TX is requested or on ... Nothing changes the frequency or mode on the air." Not fixed: #108 is open.
- test.11 has the fault: the glue file as imported into this repository (56c20eee, the snapshot of the fork's test.11 tag eaf48bce4) has an `act()` that runs a recall with no check for TX; the hold on `tx_held` there is only the list close's.
- "I haven't seen it on a radio": the report says "Not tried on a radio"; its checks are host tests.

## Where the brief and the sources differ
- The brief says "changes the channel". #108 says the recall (channel, frequency and mode) is what must wait for RX, so the text says the radio retunes to it, frequency and mode. It doesn't say which screen name the user sees; I wrote "on the channels". Wording to check if you know the screen's name.
- I checked the tag by its imported snapshot, since the tag itself doesn't hold the glue file (the glue lived in the old fork repository).

## GitHub release body text (for the coordinator; the release is untouched)

Add to the known issues:

- While you are keyed, turning the knob or pressing UP or DOWN on the channels changes the channel, and the radio retunes to it, frequency and mode, on the air. Not fixed in test.11. Until it is, don't turn the knob or press UP or DOWN while keyed. This is from reading the code and the host tests; I haven't seen it on a radio.

## Next
PR comment on #59 with the commit; the coordinator applies the release text.
