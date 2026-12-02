# keys-1: report

Branch keys-1 in both repositories; ui-finish merged in first (main 120a530, fork 66a9482d, no conflicts). Scope narrowed by the owner's answers (2 Dec, about 04:05 UTC); the first full map (main cac7b0d, fork ab42ce82: dial lock, double presses, quick split, attenuator, notch, scan panel) is reverted (main revert after cac7b0d, fork revert after ab42ce82) and the agreed subset re-applied.

**Nothing is pushed since 2f33454 (main) and 7e56d997 (fork):** a pre-push hook in both repositories (`.git/hooks/pre-push`) runs `tools/merge-push-guard.sh` from the worktree, and that file exists on no branch, so every push fails. Not worked around. The coordinator needs to push keys-1 in both, or fix the hook.

## Items
1. Key driver, main 606f7e7: KEYS_EV_REPEAT each 200 ms after the long (1.5 s) for the codes in keys_state_t.repeat; no short after a hold; a late scan gives one repeat, no backlog. test_keys test_repeat (new). The knob/MENU double press is not built (the owner: not now).
2. The map, main 1b58e50 and a test fix after it, fork 0d6c9736:
   - ▲ ▼ hold: TUNE10 per event; the glue sets ▲ ▼ to repeat, and a repeat acts as the hold (uk_route, chanui).
   - ◀ ▶ press: one tuning step (glue tune_by; the knob stays on UHSDR's path). Hold: UK_A_SCAN, queued to chanui as LEFT_LONG/RIGHT_LONG: band scan in VFO mode, memory scan (skip-marked left out, as scan_start_memory) in channel mode.
   - While scanning: uk_route's new UK_S_SCAN sends every key to chanui; ◀ ▶ press skips that way, any other key (CUI_K_OTHER) and a knob turn stop it, PTT as before (read only). UHSDR sees no key while scanning.
   - BAND hold: channel mode (uk_route, uk_chan_codes: BAND in, AF out). AF hold: mute (speaker volume to 0, restored on the next hold; "Muted: hold AF").
   - Channel mode: ▲ ▼ held step on; the store pick moved from ◀ ▶ hold to ◀ ▶ press (the hold now scans).
   - Tests: test_uikeys (map table, route incl. UK_S_SCAN, mute, ◀ ▶, no key sends but NUM/TUNE/`.` holds), test_chanui (scan keys, repeat stepping, pick).
3. docs/keys-plan.md: the owner's decisions and a Not now list (docs commit after the test fix).

## Checks
Host tests run by hand on the final code: keys 0 failed, uikeys 7252 checks 0 failed, chanui 0 failed (the last after the pick test fix). Not run: the full `make -C firmware check test` and panelsim check.py on the final commits (budget gone; an earlier full run was on a superseded commit and does not count). No ARM build.

## Next
1. Fix the push hook or push keys-1 in both repositories.
2. Run `make -C firmware check test` and panelsim check.py on the final commits; the fork glue is unbuilt (coordinator's ARM build).
3. CW keyer path (owner's condition, not done): Modes list, on CW, ▶ opens UK_P_CW (uikeys modes_key: UK_LR on row UK_MD_CW → UK_A_PANEL, UK_P_CW; glue apply opens it as a panel); SET row and web app link. Until then the CW keyer panel has no key path on the radio (test_uikeys marks it UK_KEYS).
4. Item 3: scan settings as SET rows and config ids from 554 (EEPROM_FIRST_UNUSED; uiapps' _Static_asserts tie UA_ID_END and UK_ID_MODE_KEYS to it), the range between two channels, priority check; web app link.
5. Unused now: uk_entry_t has no double-panel field (reverted). Key line for mute and the yellow scanning label: drawing for ui work.
