# dmr-static-2: the stock's DMR fields, call flow, boot forms, key-up and audio

Brief `docs/briefs/dmr-static-2.md`. Static reading of the stock V3.7.2 app (SWD backup, `tools/stock-ana.sh`, capstone scripts in the job folder) and the maker's CT3258 packet document (field names only) (corrected 23 Dec 2026: the backup is V3.7.2). No code, no build, no device. Details: `docs/dmr-design.md`.

## Found
- The brief and the code disagree: `0x0807E45C`-`0x0807E554` aren't field wrappers but the local handlers of a packet server (`0x0807E5A0`, fed by `0x0807E680`) that forwards other packets to the module unchanged. High.
- The real builder (high): type `0x0808063C`, field `0x0808064C`, send and wait `0x080807B0`; 69 field sites in one-field wrappers. Digital mode byte `0x24000F79`: 2 DMR, 1 dPMR (high).
- Call flow (medium to high): boot block, ACK read, versions; set-up; DMR call option (0x79) from `0x2405EF88`/`0x2405F1B4`; channel (DMR_CC 0x77 then analog and squelch fields); key-up WORK_MODE then DMR_CALL_START 0x78; unkey CALL_STOP 0x21. Table in the design.
- Boot forms (high for code, medium for meaning): sender `0x08080168` (not `0x08080128`); form 0 DMR, form 3 dPMR, forms 1 and 2 only from `0x0808476E` (not known). Offsets and SHA-256 in the design.
- Key-up (medium-high): keying `0x0804781C` -> frequency set `0x08046FD4` -> DMR stack, skipping the PB13 BK4819 tune. No frequency or power field is sent to the module (no SPI pass-through sender). Medium: with DMR on, bit 10 of expander object `0x24000B3C` (expander 7) follows the DMR flag (new row 59).

## Not traced (budget)
- Own and called ids, group id, full LC senders (perhaps the generic sender `0x0808E4EC`); the set-up values; what `0x2405EF88` and `0x2405F1B4` are; the sector-14 DMR fields beyond `docs/reports/calib-format.md`; PB9/PB12; the main board's relays, PA and the TX range and watt checks on the DMR key-up path.

## Docs changed
- `6469f1ef`: `docs/pin-map.md` (PC9-12, PH9-12, PH14, PH15, PI0, PI10, PF10, PG11), `docs/hardware-reference.md` (DMR voice, the 8-bit bus, the SCT3258), dated notes atop `docs/reports/dmr-trace.md` and `apps-trace.md`.
- `234d1743`: `docs/dmr-design.md` (packets, boot forms, key-up and audio, jobs 2 and 4); `docs/hardware-unknowns.md` rows 10, 16, 38, 56, 57, new 59, the SPI NOR row 46 renumbered 58 (no other doc referred to it), list item 18.
- Docs only; no tests run. Scratch: `$CLAUDE_JOB_DIR/tmp/dmrs2-ana`, `dmrs2-scripts` (not in any repository).

## For the sitting (job 4)
- Halts at `0x080807B0`, `0x0807E112`, `0x08080168`: every packet and the boot form, on boot, channel change, and with the module on; `0x2405E1EC`, `0x24000F79`, expander 5's cache in FM and DMR; PB9, PB12.

Next: job 3 `dmr-bootblock` can use the form 0 hash; a short static job for the id senders (`0x0808E4EC` callers) and `0x2405EF88`/`0x2405F1B4` before the import.
