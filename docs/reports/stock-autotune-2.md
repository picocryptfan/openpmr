# stock-autotune-2: where the stock V3.7.2 moves the tuner relays without a long TUNE press (21 Dec 2026)

Brief `~/.local/state/openpmr/briefs/stock-autotune-2.md` (local). Docs only, static. No radio, no build, no key-up. Follows #228 (`docs/reports/stock-autotune.md` on its branch).

## Method
- `tools/stock-ana.sh listing` on the SWD backup's app (linked at `0x08020000`, V3.7.2), in this job's own scratch folder, deleted at the end. `ts` = `0x2405d3a0`, config `0x24017014`, tuner state `ts+0x143` (0 bypassed, 1 match in use, 2 armed), as in `tuner-stock-read.md`.
- Searched every direct call to the relay writer `0x0805cd58`, the bypass `0x0805d260`, the recall `0x0805cf4c`, the stored-match check `0x0805ced4`, every routine from `0x0805cd58` to `0x0805d5f4` and its callers, every reader and writer of `ts+0x143` and of VSWR-TUNER (`+0x262`), and the callers of the SWR routine `0x08046638`. Calls through a pointer are not excluded.

## Paths that move the tuner's relays (all read in code unless marked)
1. **Power-on.** The start-up routine `0x0806d270` calls the bypass `0x0805d260` (relays written to the bypass set, state 0), then `0x0805ccc4`. No carrier. Fires at every power-on.
2. **Short TUNE press** (`0x0805d29c`, reached from the key switch at `0x0805820e` when `ts+0x51a` is 0 or 1; long press is above 1). If the band has a stored match and the state is not 1, it recalls the match into the relays (state 1, T icon green). Otherwise it writes the bypass set, then sets state 2 with the band's match cleared when config byte `+0` is non-zero, else state 0. No carrier on either branch.
3. **Bypass on other events.** `0x08051d74` (in the routine that sets `ts+0xa9`, when the state is 1), `0x08056da2` (when `ts+0x64` is 0x80 and the state is 1) and `0x08051b5e` (when its argument and the state are both 0) write the bypass set. No carrier. What triggers each (mode, band or screen change) is not identified.
4. **Manual relay stepping.** `0x0805d570` takes sub-commands 0x14-0x17 from `0x08057080` (inside `0x08057038`, called from `0x0805a076`): 0x14 and 0x15 step an inductor or capacitor index and rewrite the relays (`0x0805d3b0`, through `0x0805cd58`), 0x16 cycles a selector 0-3 at `0x24036729`, 0x17 calls `0x0805ce24`. No carrier from these routines. Which screen or keys send them: not identified (a manual L/C adjust, inferred from the stepping).
5. **Long TUNE press** (`0x08057618`): keys a CW carrier at the sweep's power level and runs the tune step `0x0805d7f0`, as #228 found. The step first recalls the band's stored match and measures; at or under 1.05 x VSWR-TUNER it keeps it and ends; only above that does it run the relay search. This is the only place the SWR is compared with VSWR-TUNER.
6. **VSWR sweep** (`0x08057650`, `0x080577bc`, from `0x08046618` when config byte `+1` or `+2` is set): steps the frequency and keys carriers through the keyer with argument 0; no tuner routine among the callees of `0x080577bc` (`0x08057650` per #228).

## Not found
- No recall on a band or frequency change: the recall `0x0805cf4c` has only the short-press and tune-step callers (confirmed).
- No tune at key-up and none at a high SWR in TX: the SWR routine `0x08046638` has one caller (`0x08059b7c`), which ignores its result. With config byte `+0` set, that routine returns early, before the call to `0x08048558` (not identified), on its non-trip path; it calls no tuner routine.
- No reader acts on state 2: every reader of `ts+0x143` tests for 1 or 0. So the "armed" state set by a short press starts nothing by itself in this image.
- No tune at power-on or mode change beyond the bypass writes in 1 and 3.

## Best fit for "tuned on its own, no external tuner"
- No path in this image runs the search without a long TUNE press. What looks like tuning without a carrier is path 2 (a short press recalling a stored match: relays click, T turns green) or paths 1 and 3 (relays clicking to bypass). If the radio keyed a carrier while its relays stepped through a search with no long press, that is a path this read did not find (a call through a pointer, or the key switch's unidentified callers `0x08059b20`/`0x0805a100` passing a long-press code): not known.
- The owner's account in #228 (a short press arms it, it tunes when the SWR goes over VSWR-TUNER) matches the code in one respect: the long-press tune keeps a recalled match when the SWR is at or under the limit and searches only above it. It does not match a tune started by TX alone.

## What the owner could check at the radio, without keying
1. Power on: listen for one relay click near the end of start-up (path 1).
2. On a band not tuned since power-on, a short TUNE press: one click (bypass), T stays grey (path 2, no match).
3. On a band tuned earlier this power-on, a short TUNE press: a click and T turns green (path 2, recall). After a power cycle the same press gives grey again (matches are RAM only).
4. Band change with no TUNE press: the tuner's relays should not click (recall is not called). A click there means either relays outside the tuner or a path not found here; which relays click on a band change is not known. A short press while T is green bypasses (path 2), so a second press reads as "off".
5. If the owner remembers whether the T icon turned red (carrier keyed) during what they saw: red means a tune carrier (path 5 or one not found), no red means relays only (paths 1-4).

## Next
- Done. Open: the triggers of paths 3 and 4, and the two callers of the key switch; an SWD break on `0x0805d5f4` during normal use would settle whether a search ever runs without a long press.
