# datac-host: codec2's data modes on the host (ARQ design job 1)

Brief `docs/briefs/datac-host.md`, branch `datac-host` from master 85b109c. Fork untouched. 3 Dec 2026.

- **Pinned (e48d707):** `firmware/third_party/codec2` at tag `1.2.0` (06d4c11, Jul 2023), upstream's only release tag (master is at 310777b, Mar 2026). LGPL-2.1, noted in `firmware/Makefile` with ft8_lib's and JS8Call's licences. `make -C firmware codec2-host` runs codec2's cmake (static, Release `-O3`) into `firmware/build/codec2-host/` at `-j2`: `libcodec2.a`, `freedv_data_raw_tx`, `freedv_data_raw_rx`, `ch`.
- **API (2512d91), `firmware/datac/datac.h`:** `datac_open(DATAC0|1|3|4|13)` / `datac_close`; `datac_payload_bytes` (CRC excluded); `datac_send(d, payload, n, out, cap)` writes preamble, one frame with its CRC16, postamble (`datac_burst_samples`) as 8 kHz int16, -1 on a wrong length or short buffer; `datac_receive(d, block, datac_rx_want(d), &frame)` gives -1 refused, 0 nothing, 1 a frame (`payload`, `len`, `snr_db`, `crc_ok`; a bad CRC carries no bytes). Burst mode, one frame a burst, over codec2's freedv raw-data API; nothing copied from codec2.
- **Allocator:** codec2 still mallocs. On the host, `datac/datac_heap.c` counts it (linked with `-Wl,--wrap=malloc,calloc,realloc,free`; current bytes and high-water mark). The arena is not wired yet: job 2.
- **Tests:** `test_datac`, 80 checks, 0 failed (on 6ada3ee's code), added to `make test`. Each mode: burst bit for bit against `freedv_data_raw_tx` (with its leading and trailing silence zero); own loopback, exactly one good frame with the payload; `freedv_data_raw_rx` gets the payload from our samples; a burst cut to its first quarter gives no frame; short payload, short buffer, wrong block refused; every byte freed on close. `make -s -C firmware check`: clean (bdbb1f0).
- **Found:** a burst cut at its middle still decodes in DATAC13 (rate-1/3 code, CRC good), so the test cuts at a quarter. Loopback SNR reads only about 8 dB on a clean signal (codec2's clipper, as README_data says). `freedv_data_raw_rx` needs silence after a burst to finish it.

## Figures (6ada3ee, `make -C firmware datac-table`)
| mode | heap peak | of 256 KiB | RX CPU ms a s of audio | TX CPU ms a burst | burst |
|---|---|---|---|---|---|
| DATAC0 | 261 648 B | 100 % | 164 | 7 | 0.66 s |
| DATAC13 | 381 804 B | 146 % | 112 | 22 | 2.20 s |
| DATAC3 | 659 396 B | 252 % | 82 | 36 | 3.41 s |
| DATAC4 | 782 284 B | 298 % | 69 | 54 | 5.39 s |
| DATAC1 | 1 265 120 B | 483 % | 73 | 54 | 4.40 s |

Heap peak: over open, one burst sent and one received; stack arrays (codec2 uses many) not counted. CPU is wall-clock-free `clock()` time on this PC; RX includes silence, which burst acquisition searches as hard as signal. Not compared with `test_ft8` (its decode isn't timed per frame).

AWGN through `ch` (default SSB filter), 20 bursts a point, SNR in 3 kHz corrected for the bursts' on:off ratio, packet error rate: DATAC4 -9.4 dB 0.95, -7.4 0.00, -5.4 0.00; DATAC3 -5.5 1.00, -3.5 0.00, -1.5 0.00; DATAC1 +0.3 1.00, +1.3 0.05, +2.3 0.00.

## Design doc (a8849b5, bdbb1f0)
`docs/arq-design.md` §1: the floor column was AWGN "from memory" but README_data's figures are multipath-poor operating points; the table now gives both, each marked published or measured, with frame and burst lengths. DATAC4's 54 B stands (README's 56 counts the CRC). The 41 KB DATAC1 demodulator estimate is replaced by the measured heap: codec2 as it stands is over the arena in every mode but DATAC0, not only DATAC1. The CPU guess "under 10 %" is replaced by the host figures and marked open.

## Next
- Job 2: our int16 layered min-sum LDPC decoder for DATAC1, bit for bit against codec2's on the host, code tables in flash; and, from the heap figures, the receiver's own buffers too (230 KB at open even in DATAC0): find what codec2 allocates (`ofdm_create`, burst `rxbuf`) and lay a lean state out in the arena, with codec2's malloc routed to `arena_take` on the radio. Then the flash all of it needs.
- RX CPU on the M7: the burst acquisition search may not keep up at 400 MHz (guess); measure on the radio (job 3) or cut the search.
- AWGN floors for DATAC0 and DATAC13, more bursts a point, and fading (`ch --mpp`).
