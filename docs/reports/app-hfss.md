# app-hfss: the HFSS tile, the frequency hopping screen (app series 5)

- Shows: Hopping (on, off, "on, starts in receive", or off with why a start was refused), hop set (range in MHz or memories first-last), channels and step, rate and dwell, pattern (keyed or stock), key (slot and its id, never the key), sync (synced, holding, no sync, no sync yet), time from (GPS pulse, phone or laptop, sync burst, own clock; the Hop time mode beside it), and now (the current channel and frequency, "Meet ch" when parked on the rendezvous channel). Refreshed twice a second. Amber: a refused start, no key, hopping with no sync.
- Does: the knob's press or 1 turns hopping on or off, 2 picks the other hop set, hold MENU or the press goes back. Both change the Hop rows as UHSDR's menu item does, then `Pmr171Hop_Changed` (the set's TX range check, the key, the start), so TX policy and txprotect see the same set; a refusal shows on the bottom line. Hop's PTT refusal while on is unchanged.
- Reuses: `firmware/hop/` (hopsync's `hs_state`, `hs_src_now`), `pmr171_hop_glue.c` (new `Pmr171Hop_Screen`, `Pmr171Hop_Ui`), the GPS screen's row drawing. Not the menu's `Pmr171Menu_Step`: it shares one pending-step state with CAT's SET_STEP.
- Commits: main b572c721 (uiapps view, rows, keys, host tests), e112fa1c (panelsim scenes hfssoff, hfss, hfssnosync); fork a513af2b (glue), f0c682db (enum checks as ints: a513af2b's build had 9 new -Wenum-compare warnings).
- Checks: test_uiapps 22,792 checks, 0 failed. On main e112fa1c and fork a513af2b: `make -C firmware check test` rc 0, no suite with a failure (test_hop 77, 0 failed); panelsim check.py rc 0, the three hfss scenes ok, 0 FAIL. f0c682db changes only pmr171_hop_glue.c, which neither of those builds.
- Build on fork f0c682db: rc 0, 36 warnings (base 36), layout and legacy checks ok, bank 1 79,008 B free (above the 65,536 B floor).
- ELF: `/home/user/Work/pmr171-open-source/build/flash/app-hfss-f0c682db.elf` (9,283,296 B).
- Not done: memories as a hop set still refuse ("MEMORIES: NOT YET", from the hop glue); TX hops are still refused while Hop is on.

Owner's radio steps:
1. Apps, HFSS (tile 4): Hopping Off, the range from the dial, 20 channels 25 kHz apart, 10 hops/s, the key slot and its id or "no key".
2. With no key in the Crypt slot, press the knob: stays off, the bottom line says why.
3. With a key, press the knob in receive: Hopping On, Now moves, Sync "No sync yet" and Meet ch until a GPS pulse or the app's time; with the GPS fixed: Synced, GPS pulse.
4. Press 2: Hop set Memories, which refuses ("MEMORIES: NOT YET"); press 2 again for the range. Hold MENU: back to the apps; the status bar's HOP mark matches.
