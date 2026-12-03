# datac-host: codec2's data modes on the host (ARQ design job 1)

Brief: `docs/briefs/datac-host.md`. Branch `datac-host`. Running record; final figures below as each item lands.

## Done
- Item 1: codec2 pinned at tag `1.2.0` (06d4c11, 20 Jul 2023: upstream's only release tag; master is at 310777b, Mar 2026) as `firmware/third_party/codec2`. LGPL-2.1, noted in `firmware/Makefile` beside ft8_lib's MIT and JS8Call's GPLv3. `make -C firmware codec2-host` runs its cmake (static library, Release) into `firmware/build/codec2-host/` at `-j2`: `libcodec2.a`, `freedv_data_raw_tx`, `freedv_data_raw_rx`, `ch`. Its `README_data.md` lists all five modes (DATAC0, 1, 3, 4, 13).

## Next
- Item 2: `firmware/datac/` over codec2's freedv raw-data API, test_datac.
