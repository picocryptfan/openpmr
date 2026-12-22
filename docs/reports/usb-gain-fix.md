# usb-gain-fix: the Line in gain row with USB audio

Part of #237 (job 11c of the USB control plan), from the remote-audio report (#247, lines 20 and 55). Fix commit fc92b510, from master 642cfbdf. No radio.

## The reading, confirmed
- `codec.c:490` was `ts.tx_audio_source != TX_AUDIO_DIG || ts.tx_audio_source != TX_AUDIO_DIGIQ`: a source can't equal both, so it was always true. The comment under it ("we change gain only if it is not a digital tx input source") states the `&&` intent. Whether UHSDR upstream has the same line: not known, this repository holds one imported snapshot (56c20eee) and no upstream history. The stock firmware is not UHSDR code; what it does here is not known.
- So on a TX start with USB audio or USB I/Q picked, `Codec_LineInGainAdj` (`codec.c:670`, the analog codec's line input register, `:663`) was given `tx_gain[TX_AUDIO_DIG]` or `[TX_AUDIO_DIGIQ]`: the row's value, or the computer's volume control (0-100, `usbd_audio_if.c:456-463`), into a gain the row bounds at 3-31.
- That gain does not reach TX: with those sources the TX samples come from USB (`tx_processor.c:979`) at gain 1 (`:392-395` for USB audio, the `default:` at `:397-399` for USB I/Q). The row's value set only that codec gain, so it looked like a TX level and did nothing to TX.

## The fix (fc92b510)
- `codec.c:490`: `&&`. The mic takes the branch before (`:484`), line left and right still pass, so their TX level is unchanged.
- Line in gain (id 79, `settings.c`): `ST_F_GLUE`; the glue's `st_row_text` shows "set by computer" while the source is USB audio or USB I/Q, and a change then is refused with "USB audio: the computer sets the level" (`pmr171_uiapps_glue.c`, the row's set). Help: "With USB audio or USB I/Q, the computer's audio level sets TX."
- `development/hidden-settings.md` line 88 said the row was the USB TX gain too; corrected in the docs commit with this report.

## Tests (on fc92b510)
- test_settings: 6433455 checks, 0 failed; with the three source files at 642cfbdf, 1 failed ("Line in gain: its text from the glue").
- test_menuwalk: passed; with the source files at 642cfbdf, 3 FAIL lines (the codec condition, the row text, the refused set). These are checks on the source text: the glue is not built on the host.
- panelsim set scene (7c1d3d68, tools/panelsim/main/sim_main.c:512-538): with USB audio picked a Line gain write is refused (the link's 3), the stored USB gains and the display are unchanged and the row reads 'set by computer'; line left and right as before. #248's merge check had failed it, 139/140. Not run here: a merge check was running (check-226); test_settings and test_menuwalk passed on 7c1d3d68.
- Firmware: not built (a merge check and coordinator builds were running). No full host suite (the merge-check queue runs it).

## Left
- UHSDR's encoder box (`ui_driver.c:4764`) still shows `tx_gain[source]` as a number with USB audio picked. The computer's volume control still writes `tx_gain[TX_AUDIO_DIG]`, read back by the host (`usbd_audio_cdc_comp.c:339`), now acting on nothing in the radio. Whether a host scales its samples by that control: not known.

## Radio row, for a later sitting under the TX rules
1. T2 (#247): as T1, a 3-5 s key-up by Hamlib with TX audio from USB audio, at two Line in gain values (set with the source on line in, then USB audio picked again): power should not change. It held before the fix too (gain 1), so it checks for no change, not the fix.
2. With USB audio picked, Settings shows Line in gain as "set by computer", and a turn is refused with its message.
3. With line in picked, two Line in gain values still give two levels (the fix must not change the line source).
