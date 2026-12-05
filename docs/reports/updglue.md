# updglue-1 report: the radio answers the serial update's messages

Main `updglue` 93689624 (code), fork `updglue` 928d84ea. Stopped at the call budget (40) with the panelsim scenes not passing.

- Link: `oproto.c` `link_frame` no longer answers 0xB8-0xBF as unknown; they decode, get the control check, and reach the glue's `on_msg`. Bit 28 stays unset; FW_UPDATE unchanged.
- FLASH_READ (0xBD): control; span checked by decode and again with `fw_guard_range` (ERROR 3); answered with FLASH_DATA pointing at flash (up to the max payload, no copy, no stall).
- UPDATE_GET (0xBF): no size, UPDATE_STATE idle at once; a size past sector 9, ERROR 3; else SHA-256 (fwwriter's `fw_sha256_*`) in 16 KB steps a `Pmr171Oproto_Poll` call (about 1 ms each, a guess), answered when done. A later GET takes over a hash under way.
- UPDATE_BEGIN (0xB8): control; `su_begin_why` (new `firmware/fwupdate/serupd.c`): `fw_check_image` (model 5, image 6; 0xFF not stated), then `fu_why` (TX 1, a send waiting 2, the low-battery warning 3), then the floor (4). Then `fu_request`: the same fu_t, page, ▶-only and 30 s as the ROM update's; another question already up is refused with reason 0. Answer: UPDATE_STATE 1 or 2 with the reason. On closing, pushed to the asking port: cancel or time-out idle 0; ▶ re-checks fu_why and the floor, then calls `Pmr171Update_SerialGo(&fw_begin_t, port)` (weak, refuses with reason 0).
- Battery floor: `SU_FLOOR_MV` 14400 mV, half of 12.0-16.8 V (a 4S pack, a guess from the 16.8 V charger); no reading counts as under it.
- Confirm text: title "Update the firmware?", "The <link> asks to", "send this radio new firmware.", "Yes starts it over the link.", the same Yes/No keys and seconds line.
- Deviation from the brief: fwprog's `fw_handoff_t` isn't on any branch yet, so the seam is `Pmr171Update_SerialGo(const void *fw_begin_t, uint8_t port)`; fwprog's merge defines it, builds the `fw_handoff_t` and calls `Pmr171Update_Handoff`.
- UPDATE_STATE's `held`, `next`, `erased` are 0 in the app's answers (the writer's fields); the BEGIN answer carries no size or hash.
- Rule slip: I ran the three host tests once at 06:3x UTC while a merge check was running, before seeing it; every later run waited.

Checks on 93689624 / 928d84ea: test_serupd PASS (21 checks), test_oproto 0 failed (3 new checks replace the "unknown until the glue" one), test_fwupdate 0 failed. `build-uhsdr.sh firmware-pmr171` rc 0, warnings 37, errors 0, flash guard 59 checks 0 failed, layout ok, bank 1 71040 B free; the bool order line wasn't in the build's output, not checked. Panelsim: rc not 0, 59/64 scenes: the three new scenes say "unknown scene sulink" (my dispatch line in `sim_main.c` isn't the one that runs, or an earlier name check refuses them), and the two compares fail from that; every existing scene passes.

Next: in `tools/panelsim/main/sim_main.c`, grep "unknown scene" to find where scene names are accepted and add sulink, sulinkref, sulinkout there; after `pgrep -f tools/merge-check.sh` is empty, rerun panelsim check.py through capped.sh (expect 64/64), then the bool order check.
