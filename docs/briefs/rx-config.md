# rx-config: the stock's receive levels, labels and BW key on UHSDR's settings

Agent: pmr171-dev, Opus high. Call budget 60, hard: about 10 for the level table and its tests, 12 for the new fields (RFG with its gain word, A/B, HVOL), 10 for the CAT glue (levels, band, hooks), 8 for FM naming, labels and the BW key, 2 for the doc, the last 18 for the builds, the checks and the report. Written 29 Nov 2026 17:59 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 14, 15, 17 and 19 (`docs/roadmap.md`).

## Why

The stock's receive DSP is UHSDR's own with its panels on top (`docs/reports/rx-dsp.md`), and rx-panels read what each panel control sets, with its range, step and default, and which CAT level command reaches it (`docs/reports/rx-panels.md`). cat-fix made `firmware/cat` answer as the stock does and added the band table and the `set_level`, `set_band`, `in_tx` and `tick` hooks (`docs/reports/cat-fix.md`). What's left is the radio side: the levels reaching UHSDR's fields with the stock's ranges, the three controls UHSDR has no field for, the stock's names and labels, and the BW key's per-mode defaults. Our firmware has no RF, DSP or AF panel screens yet; this job puts the stock's values in one table that CAT uses now and a later panel job draws from.

## Read only

- `docs/reports/rx-panels.md` (all, 60 lines): § Table, § CAT levels reached, § Fork change list (items 1-9, taken whole). `docs/reports/rx-dsp.md` § Changes the fork needs (items 1-5; item 6, broadcast FM, is not this job). `docs/reports/bw-cat-trace.md`: its list for `rx-config` (the coordinator adds it below at merge). `docs/reports/cat-fix.md` § Next; `docs/reports/spi4-pll.md` (the gain word, R1).
- `firmware/cat/cat_dispatch.h` whole and the level and band handlers in `cat_dispatch.c` (open by function); `firmware/spipll/` (the gain word and its three bands); `firmware/rfpath/rfp_tune.h` (how a table is keyed by model and board variant).
- Fork, branch `pmr171`: `mchf-eclipse/drivers/pmr171/pmr171_cat_glue.[ch]` (after usb-glue), `pmr171_pll_glue.[ch]`, `pmr171_expander_glue.[ch]` (exp4-setting's A/B step), `ui_configuration.[ch]` (the PMR-171 ids at the end of the list), the UHSDR fields rx-panels names, `FilterPathInfo` and the per-mode filter memory, `FLAGS2_FM_MODE_DEVIATION_5KHZ` (open by function).

## What to change

Worktree `~/Work/pmr171-wt/rx-config`, branch `rx-config` here, the fork at its `uhsdr/` on branch `rx-config` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/rxpanel` (new, host-tested, beside `firmware/cat`): one table of the stock's receive controls (RFG, IFG, AGC, SQL, AMP, NR, NB, PEAK, SVOL, HVOL, BAS, TRB): range, step, default, how it is shown (IFG as threshold + 20, AGC as I-V and OFF), the CAT command that sets it and its wire offset and clamp (rx-panels § CAT levels), and the step and clamp A/B changes for RFG. Keyed by model and board variant, every model on the PMR-171 row for now, marked so. Host tests under `make -C firmware test`: each control's edges, its step and wrap, each CAT offset and clamp, B clipping RFG to 0-48 step 1, an unknown model getting the PMR-171 row. The offsets and clamps live here only: if `firmware/cat`'s handlers clamp a level as well, make them pass the wire value through and change its tests to match.
2. Fork, the glue's `set_level`: each level from item 1 reaches the UHSDR field rx-panels names, applied the way UHSDR's own menu applies it (AGC with `switch_mode`, NR and NB through their DSP set-up). UHSDR's menus keep their own ranges. CAT 0x0F, 0x10, 0x23 and 0x24 stay as now (TX-side or not traced): name them in the report.
3. Fork, three new saved settings as new config value ids at the end of the list (no existing id or default changes): RFG (default 40, the stock's code default) sent as the gain word `firmware/spipll` builds, through the PLL glue, whenever it changes and at start-up in place of the fixed word sent now, never while `txrx_mode` is TX (applied on the return to receive); A/B saved, default A, through exp4-setting's step, changing RFG's range; HVOL (50-80 step 2, default 73) stored and reported, driving nothing, the code saying its target is untraced.
4. Fork, the glue's other hooks from cat-fix § Next: `set_band` maps the stock band index to UHSDR's band (refused in TX as now), `in_tx` from `txrx_mode`, `tick` from the HAL tick, and `cat_ctx_set_model` from the board's model id at start-up.
5. Fork, labels and the BW key: FM named NFM or WFM from `FLAGS2_FM_MODE_DEVIATION_5KHZ`, MODE long press toggling it in FM; FM filter widths shown two-sided (7.2k, 10k, 12k) by a label table beside `FilterPathInfo`, no DSP change; the BW key and RIT/XIT as in § bw-cat-trace's list below, SSB keeping UHSDR's paths to 10 kHz; the AM mask stays UHSDR's (AM and SAM). RF long press toggles USB/SDR (`pmr171_usb_sdr`, config id 436, from usb-glue) with an SDR label while it is set, as the stock's RF long press does (`docs/reports/usb-glue.md`).
6. `docs/hardware-reference.md`: the RFG gain word as our firmware sends it, in one line.

## Leave alone

No device, no `openocd`, no flashing. `firmware/txpolicy/` and every TX-side bit: mic, compression, power, PTT stay as they are; `set_level` never reaches a TX setting. The config store code, sectors 0, 14 and 15 and the serial EEPROM. `pmr171/`. The panel screens (a later job). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4 and links nothing new. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin rx-config` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/rx-config.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/rx-config.md` (at most 50 lines): commits in both repositories, each item with its tests, the new config ids, the warnings, what a device run would confirm (each CAT level moves its UHSDR field; RFG changes the gain word on SPI4 and the noise floor; MODE long press names WFM; the BW key's cycle per mode), what the panel screens job needs, Next.

## bw-cat-trace's list for rx-config

From `docs/reports/bw-cat-trace.md` § 5a, items 1 and 5 (its items 2-4, the CW panel, go to a later CAT job with its § 5b):

- BW key: step with `PATH_ALL_APPLICABLE` up and down (UHSDR's encoder call), wrapping, and keep the result as the mode's last used path, per mode and not per band; FM keeps its slots 1-3. Test: in SSB, 62 steps up return to the start path.
- RIT and XIT: CAT 0x29 and 0x2A, value d0 - 60, on UHSDR's RIT and XIT values, on while nonzero. Test: CAT 0x29 with d0 70 gives +10 and RIT on.
- Start path (`docs/reports/start-trace.md`, high): the stock never saves the filter path, so every power-up starts each mode on its first allowed path (CW and SSB 4, AM and SAM 66, FM 1), and a settings reset starts on LSB. Ours keeps UHSDR's saved per-mode path, an improvement (the coordinator, 29 Nov 2026); with nothing saved, each mode starts on that first allowed path. WFM: the stock's MODE long press in FM is a plain deviation toggle with no band, frequency or filter test (spectrum-trace, high), so offer it at every frequency we receive.

## After

The coordinator merges `rx-config` (fork first), then the next item in `STATUS.md` § Pick up here.
