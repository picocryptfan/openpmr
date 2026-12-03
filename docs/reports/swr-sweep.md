# swr-sweep: the SWR sweep and its live mode

Branch `swr-sweep` here (from 3317bff) and in the fork (from 96ead058), both pushed. No device, no key-up, nothing flashed.

1. Engine `firmware/swrsweep/` (C11), cc5910f: `test_swrsweep` 65 checks, 0 failed (config and filter edge, formula, a full sweep, unread points, every stop, a policy refusal at point 5, the real policy with TX lock, live repeat and stop, TOT). Tick-driven; the port is the TX policy's key-up answer and the filter selection for a frequency.
   - Stops: stop key, PTT, any txprotect trip or refusal but SWR (temperature, battery, TOT, clock, unknowns), the policy refusing a point (asked before each point is tuned; that point is never tuned, the ones before are kept), keyed past TOT-TIMER (live too; TOT off: 60 s keyed cap, my default), power not the lowest step (at the key-up or while keyed), the radio leaving TX. Forward under 0.25 W (`SWR_MIN_CALC_POWER`) marks the point unread, never a stop.
   - Key-up: tune point 0 and set the lowest power unkeyed, key on the next tick only at the lowest. The scan flag is out exactly while keyed.
   - Filter edge: refused at the start, never split ("Crosses a filter edge"): every point's band-pass entry and low-pass setting must match the first's, so no relay moves while keyed. A hardware-bound row isn't enough (2.7-5.2 MHz spans two filters). 80 m up to 4.000 MHz may hit the 4 MHz band-pass edge: checked on the device.
   - Defaults: 59 points (one per 5 px of the mockup's 290-px curve; the mockup has no count), settle 10 ms (2-200), dwell 20 ms (5-500): readings averaged, then UHSDR's formula, kept x100. Best match: the lowest read point, first on a tie. Settle, dwell and the sweep rate are guesses until measured on the device.
2. Fork glue, d0e2925c and 665216e6 (`pmr171_swrsweep_glue.c`, hooks in ui_driver.c, meters, txprotect and uiapps glue); 6d89db0 here (DOT key, mockup keys). Carrier: UHSDR's tune through `RadioManagement_Tune` (the policy's key-up check, txprotect) at `PA_LEVEL_MINIMAL`; each point through `Pmr171TxPolicy_CheckTx` before `df.tune_new` moves; `.swr_scan` from the sweep only. MENU sweeps once, DOT runs live, either stops a running one. The view draws the curve, best match, marker SWR, and the state in the strip (sweeping, live with its count, last sweep, or why it stopped). Receive image: the glue is stubs; MENU and DOT give the old refusal text. `test_uiapps` 25556 checks, 0 failed.
3. Panelsim, 6383d37: the glue and core added to its build; 36/36 scenes pass, 0 new fork warnings. The three new scenes were not made (Next).

Checks (fork 665216e6, main 6383d37): `firmware-pmr171` rc=0, 37 warnings, none in changed files, layout ok; `firmware-pmr171-rx` rc=0, layout ok, bank 1 106468 B free; `node tools/mockup-shot.js` rc=0; `make -s -C firmware check test` rc=0, every suite 0 failed (`test_swrsweep` 65 checks).

Device test for the owner (each key-up yours, you there): dummy load first, then the antenna on 20 m (14.000-14.350) and 40 m (7.000-7.300); MENU once, then DOT and MENU to stop. Watch: the power stays at the lowest step (wattmeter), the dial moves point by point, no relay clicks mid-sweep, the radio unkeys at the end, on MENU, on PTT and at TOT; the dial and power come back after. Measure: the real lowest power, settle and dwell that give steady readings, sweeps a second.

Next:
- Device: whether `df.tune_new` moves the carrier while tune is keyed (the main loop's frequency update in TX); whether tune in SSB modes offsets the carrier.
- Scenes: finished sweep, live mode, the receive image's refusal (panelsim needs a way to seed the sweep, e.g. ticking the engine with made-up readings in sim_main.c).
- The key bar still says "sweep: off" in the TX image (`b_swr` in uiapps.c); a range setter (start and end) and band pick from the region plan; saved sweeps; the protocol and web app (item 4). The fork's `ui_menu.Td` is rewritten by each build (as tx-policy noted).
