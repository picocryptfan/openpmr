# fx25-diag: FX.25 counters shown by `run.py diag`

Branch `fx25-diag`, from `fx25-tx` at fa02cda6 (#183). Written 19 Dec 2026.

## What changed (3706133a)
- `struct pk_count` (`firmware/packet/fx25.h`, defined in `fx25.c`, symbol `pk_count`, magic `PKC1` 0x504B4331), 7 words, counted since boot: AX.25 frames from the deframer (a clean FX.25 frame's too), FX.25 blocks decoded to a frame, of those the frames only FX.25 gave (not a duplicate of the deframer's), bytes the RS decoder fixed, FX.25 blocks refused (RS failed, no frame, or FCS bad after correction), frames sent as FX.25.
- Counted in `fx25_rx_bit` and `pktrx.c` (`from_hdlc`, `from_fx25`); the send in the APRS glue's `tx_levels` when `fx25_tx_build` gave the bits.
- `run.py diag` reads `pk_count` after the other blocks (absent in an older image: no line, no refusal) and prints `packet: N AX.25 frames from the deframer; FX.25: N frames decoded, N of them only by FX.25, N bytes fixed, N blocks refused; N frames sent as FX.25`.
- A radio run shows FX.25 working when "frames decoded" moves; "only by FX.25" and "bytes fixed" move when FX.25 saved a frame the plain deframer lost.

## Where the counters live, and why not `pmr171_linkdiag`
The brief asked for words in `pmr171_linkdiag` if `run.py diag` reads the counters there. `run.py diag` reads a block per subsystem (`pmr171_knobdiag`, `pmr171_txlast` and others, each optional), so the counters got a block of their own instead. Checked on every open pull request's head (19 Dec 2026): `pmr171_linkdiag` is 48 words on all but `ft8-stall` (#176), which takes words 48-78. Words after it would have needed 31 words held empty here and a conflict in the struct on merge; a symbol of its own needs neither. If the coordinator wants linkdiag words, the next free one is 79.

## Tests (all on 3706133a)
- `test_fx25`: 428 checks, 0 failed; new `test_counts`: clean FX.25 frame, one with 3 fixed bytes, a refused block, a plain frame.
- `test_aprs_glue`: 101 checks, 0 failed (new `test_fx25_sent_count`: off counts no send, FX.25 16 counts one); `test_aprs_glue_rx`: 4 checks, 0 failed.
- `test_il2p` (feeds `pk_rx`): 1081 checks, 0 failed.
- `pytest tools/swd/test_run.py -k diag`: 25 passed (new `test_diag_packet`: the line, and an image without the symbol).
- Before the change the new tests did not compile (no `pk_count`).
- Images: both build (Builds).

## Builds
- `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` on 3706133a: both exit 0, their layout, EEPROM and pin checks ok.

## Next
- Coordinator: review, merge-check, merge into `fx25-tx`. A receive run on the radio with FX.25 traffic would show the counters move.
