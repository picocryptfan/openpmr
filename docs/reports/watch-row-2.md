# watch-row-2: events the keys runs can trust

Brief `docs/briefs/watch-row-2.md`. Branch `watch-row-2` from `origin/master` 3ce0b2f. Code in 484c014 (`tools/swd/run.py`, `standin_openocd.py`, `test_run.py`); docs in their own commit.

## Rules

- `keys`: an event is a change in the key map word (`KEY_NAMES` bits). GPIO and EXTI bits only annotate the event open at the time (or within the 300 ms gap after it); outside one they are listed as "changed outside events, not counted".
- `keys` and `encoder`: activity shorter than `--min-ms` (default 100) is a blip: listed in the summary (time, length, bits) and in the record, never counted toward `--events`. `encoder` keeps its A-edge count. `bt` has no minimum (left as it was).
- Every set: a bit changed for more than `--stuck-s` (default 5) moves to the baseline. The summary names it with its time; it leaves the open event, and an event left with no key map bits (or no bits, for the other sets) is dropped. Passes come only on a change, so the 250 ms ticks check for stuck bits too.
- The record keeps each pass that differs from the last in bits that aren't noisy, plus one pass a second; `WATCH_KEEP` is gone. The summary gives the count of passes left out. `bt` keeps a pass whenever the buffer changed as well.
- `--min-ms` 1-5000 and `--stuck-s` 1-600; other rows refuse both.
- The act line for `keys` said "hold each key about 2 s"; it now says tap once, about half a second, never a hold (the hold incident). Not named in the brief: the coordinator may want to check it.

## Tests

New, on the stand-in: a one-pass map blip not counted with `--events 1`; a map bit stuck from +1.0 moved to the baseline at about +6, then two taps read as events 1 and 2; 60 s of a PB bit flipping every pass (6667 passes) with a tap at +45, the tap's pass in the record, over 4000 passes counted as left out, one pass a second kept to the end. `test_watch_cap_and_no_event` checks the two new refusals. The stand-in gained `"toggle": {addr: [period_ms, mask]}`.

`tools/swd` 106 passed on 484c014 before the docs commits; the final checks are in the hand-back with the commit they ran on.

## For the coordinator

- The Known limits line on these faults is only on local `master` (f633092, not pushed when this branch started), so this branch can't remove it: drop it at the merge. `docs/device-runs.md` row 14-36 is untouched (it already says taps); `--events 22` there is reliable again with this fix.
- A single fast encoder detent shorter than 100 ms reads as a blip; `--min-ms` lowers it.
- An event that a stuck bit held open keeps any key pressed in that window, with a length up to the re-baseline time.

## Next

Device run of `watch --set keys` (owner present) to confirm on the radio.
