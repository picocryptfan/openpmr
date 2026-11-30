# ft8-host: FT8 and FT4 on ft8_lib, the mode arena and the slot engine

Brief `docs/briefs/ft8-host.md`, branch `ft8-host` from master 1a465c1. Host only: no fork, no device, no `tools/build-uhsdr.sh`.
Commits: 8535f38 ft8_lib submodule; 315ef03 mode arena; 0014204 FT8/FT4 module and tests; 691c0aa `ft8-size`; f0aec67 roadmap 58, 76 and coverage FT8, FT4 point here; report commits fcef3b2, 998d80d, 73fea84 and this one.

## Submodule

`firmware/third_party/ft8_lib` from `https://github.com/kgoba/ft8_lib.git`, tag `2.0` (50ee0c0, 31 Oct 2023), the newer of its two tags (0.1, 2.0); upstream head is one commit past it. `LICENSE`: MIT, (c) 2018 Kārlis Goba, kept. Nothing changed inside it, nothing copied out. Built from source by our Makefile with `-std=gnu11`: its `message.c` calls `stpcpy`, which plain c11 hides; no patch needed. Its `common/monitor.c` (the spectrogram, with malloc) isn't used: ours builds the same `ftx_waterfall_t` layout in the arena, with its `kiss_fftr` on a work area we give it.

## Items and tests

1. Mode arena, `firmware/arena/` (test_arena): one region, one owner at a time, claim, aligned take, release, a guard pair at each end checked on release and on the next claim, high-water per owner. Tests: claim, a second claim refused (the holder's too), a take by a non-owner refused, an exact fill, an overrun at the top and an underrun at the bottom caught, a stray write while free counted at the next claim.
2. `firmware/ft8/` (test_ft8), no allocation, all in the arena. Slot engine: FT8 15 s, FT4 7.5 s on UTC, UTC = local + `offset_ms` (the setting, for GPS or the web app's time); `fx_poll` gives `FX_EV_SLOT` at each slot start (a send goes then) and `FX_EV_DECODE` once the spectrogram is full (14.88 s, 7.49 s); a clock jump over 20 ms is followed; a slot whose audio starts over 1.5 s late isn't decoded. Feed: float audio at 12, 24 or 48 kHz with its local time, low-passed and decimated to 12 kHz. Decode list: up to 50 a slot, duplicates dropped; text, to, de, extra, grid, report, kind (CQ, call, grid, report, R-report, RRR, RR73, 73), SNR (estimated, dB in 2500 Hz), offset in Hz, dt in 10 ms, slot; `fx_parse` lists a typed text the same way. Sequencer (`fx_seq.h`): CQ, answer, report, R-report, RR73, 73; a missed reply resends the step, 3 resends (`retries`) then give-up, `cq_max` CQs, stop; an answer to a call (not a CQ) starts at the report. Send: ft8_lib's encoder for the tones, GFSK (BT 2 FT8, 1 FT4) made as pulled at the TX path's rate after a lead of silence. Samples only: nothing is keyed.
3. Tests: the table below; the slot boundary at offsets -1300, -40, 0, +40, +1300 ms in both modes, and audio laid on UTC decoding at dt 0 under each; an offset jump followed and its cut slot skipped; a whole QSO with ours on both sides (exact texts and reports); B's R-report missed and both resends; the give-up (5 CQs one side, the answer plus 3 resends the other, then silence); the stop; the same QSO through the audio path at 48 kHz, 12 dB under the noise.

## Decode table (`make -C firmware ft8-table` on 0014204's code: 10 slots of 6 signals a cell, 12 kHz, white noise, 250-2800 Hz, dt -0.2 to +0.4 s; SNR error = mean estimate minus true)

| SNR dB | FT8 | FT8 SNR error | FT4 | FT4 SNR error |
|---|---|---|---|---|
| -26 to -22 | 0/60 each | | 0/60 each | |
| -20 | 3/60 | +4.3 | 0/60 | |
| -18 | 44/60 | +3.1 | 0/60 | |
| -16 | 60/60 | +2.6 | 0/60 | |
| -14 | 60/60 | +2.1 | 38/60 | +2.8 |
| -12 | 60/60 | +1.5 | 59/60 | +1.8 |
| -10, -8 | 60/60 each | +0.7, -0.3 | 60/60 each | +1.4, +0.3 |

No false decodes. Half decoded at about -19 dB (FT8) and -14.5 dB (FT4), a few dB short of WSJT-X's usual -21 and -17.5. The SNR estimate (the tone bin against the other tone bins, plus a constant set from this table) reads 2 to 4 dB high near the threshold.

## Sizes (`make -C firmware ft8-size`, M7 -Os)

- Code, constant tables included: ours 5 815 B, ft8_lib with kiss_fft 12 793 B: about 18 KiB, against coverage-design's 40 KiB.
- Arena high-water (host, 64-bit pointers; the M7's a little less): FT8 246 020 B (240 KiB) against the 175 KiB estimate, FT4 115 468 B (113 KiB) against 80 KiB; both inside the 256 KiB plan, FT8 with 16 KiB to spare. FT8: spectrogram 162 KiB over 200-3000 Hz (the default; each 100 Hz lower costs about 6 KiB), kiss_fftr's work area about 38 KiB, frame and spectrum 30 KiB, list and the rest 9 KiB.
- Stack: the decode's deepest path is about 5.7 KiB (ftx_decode_candidate 936 B, bp_decode 4 480, fx_decode 224). ft8_lib's `ldpc_decode` wants 115 KiB of stack, but nothing calls it and `--gc-sections` drops it.
- Host time (x86-64, -O2): FT8 84 ms a slot for spectrogram and decode, FT4 62 ms. A guess for the M7: 1 to 3 s a decode. The next slot's audio is dropped while a decode waits: free under 0.5 s, still decoded under 1.5 s.

## What the fork glue needs

- Audio: the 12 kHz SSB path (`ads.decimated_freq`, see `docs/reports/aprs-modem.md`), USB, float32, into `fx_feed` with each block's local time; or 48 kHz at `IQ_SAMPLE_RATE`. No RX feed while sending.
- The arena: 256 KiB outside today's AXI statics, in SRAM1-3 (one 288 KiB run from 0x30000000, coverage-design), `arena_init` once at boot; later modes claim the same one.
- `fx_poll` and `fx_decode` from the main loop, never the audio interrupt; the clock offset through `fx_set_offset`.
- TX: at `FX_EV_SLOT` with `fx_seq_tx` true, `fx_tx_prepare`, then `fx_tx_fill` per audio block into the TX path; keying only through the TX check (policy, SWR trip).
- The screen: the decode list (call, grid, report, SNR, offset, slot); picking a CQ calls `fx_seq_answer`.
- The protocol, for the web app's FT8 view: a decode-list message per slot (slot, mode, then per line SNR, dt, Hz, kind, text); commands: CQ (parity), answer a listed line, stop, the TX offset, the clock offset; the sequencer's state and its next text.

## Checks

All on 22b9a72 (code as 691c0aa): `make -C firmware check test` exit 0, every suite passing, new suites arena and ft8 (fork suites skipped, no `uhsdr/`); `make -C firmware hamlib` 33 of 33; pytest in `pmr171/` 32 passed; `node --test web/test/` 30 of 30. A fresh clone of 691c0aa with `git submodule update --init` (tag 2.0) passed `make -C firmware test`; the clone is deleted.

Next: the coordinator merges `ft8-host`; the glue in the building lane, the FT8 view in the trace lane. Then the decode's time on the M7 (fewer candidates if slow), sensitivity (a subtraction pass), the SNR estimate near the threshold.
