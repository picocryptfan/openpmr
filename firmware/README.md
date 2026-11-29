# firmware/ — open-firmware reconstruction

The stock PMR-171 firmware is a **GPLv3 UHSDR derivative** (`docs/02`). An open firmware is
therefore a *fork of UHSDR* plus reconstructions of the parts Guohetec added and never
released. This directory holds those reconstructions, written from the reverse engineering
in `../docs/` and **GPLv3**.

They are portable C11 with **no hardware dependencies** — the radio backend (synth, audio,
PA, UI, flash) plugs in behind small `ops` structs — so they build with the host compiler,
self-test, and drop into the eventual UHSDR-based firmware tree unchanged.

| module | reconstructs | from |
|--------|--------------|------|
| `cat/cat_proto.{c,h}` | A5 framing, CRC-16/CCITT-FALSE, incremental parser (incl. `7E` spectrum frames, `0x09` length-only framing) | RE + Hamlib `CRC16Check` |
| `cat/cat_dispatch.{c,h}` | the `0x08068380` command dispatcher + every `0x00–0x69` handler, reply assembly, the 5-way interface selector | `docs/10`, `docs/13` |
| `channel/channel_manager.{c,h}` | `channel_manager.c` — 1000 × 116-byte records, `0x40`/`0x41` wire codecs, flash-backing hook | `docs/11` (handlers `0x08066574` / `0x0805E830`) |

## Build / test

```
make check     # -Wall -Wextra -Werror syntax check of the cores
make test      # host build + self-tests (CRC KAT, frame round-trip, dispatch, channels)
```

The frames these emit are **byte-identical** to the `../pmr171` Python library's, which is
in turn validated against Guohetec's own Hamlib backend.

## Hamlib and PanCAT

Hamlib's own driver lists this radio as model 40001 (PMR-171) and 40002 (Q900), 115200 8N1. `make -C firmware hamlib` builds `tools/catsim/` (firmware/cat on a pseudo-terminal, a stub radio, PTT through the real TX policy check with a stub bound) and runs `rigctl -m 40001` through every command the driver marks Y or E; `tools/catsim/hamlib.sh ./build/catsim 40002` does the Q900. It skips when `rigctl` or the model is missing. PanCAT (DJ0MZ's web app) is covered by host tests in `test/test_cat.c`. Results and the open questions: `docs/reports/hamlib-check.md`.

## What still has TODOs

- `cat_dispatch.c`: handlers `0x03/0x04/0x05/0x25/0x42/0x44/0x45/0x49` — present in stock,
  exact effect not fully pinned. `0x2B` (PRE) has no stock handler.
- `channel_manager.h`: the DMR record fields (`chType`, talkgroup, colour code, slot,
  call format) are in the `_pre[0x20]` region — offsets not yet extracted (`docs/11`).
- `0x0B` / `0x2E` payload *encoders* (the radio side) — `docs/13` has the field map; the
  `fill_status` / `fill_params` callbacks are stubs for the backend to implement.

## Not here yet (Phase 5, needs the hardware dump / more RE / the GPL source)

RF-board control (synth, BPF/LPF, ATU, PA), LCD + DMA2D, touch, model/region/TX-lock,
Bluetooth/GNSS/cellular glue, MPU-9250, and the UHSDR fork itself.
