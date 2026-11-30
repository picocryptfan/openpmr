# ft8-host: FT8 and FT4 on ft8_lib, the mode arena and the slot engine

Brief `docs/briefs/ft8-host.md`. Branch `ft8-host`. Host only: no fork, no device.

## Commits

- ft8_lib submodule: 8535f38 (below).
- Mode arena (`firmware/arena/`, test_arena): 315ef03.
- FT8/FT4 module (`firmware/ft8/`, test_ft8): 0014204.

## Submodule

`firmware/third_party/ft8_lib`, upstream `https://github.com/kgoba/ft8_lib.git`, tag `2.0` (commit 50ee0c0, 31 Oct 2023), the newest of its two tags (0.1, 2.0); upstream head is one commit past it. `LICENSE`: MIT, Copyright (c) 2018 Kārlis Goba, kept. No change inside it.

Next: the decode table (`make -C firmware ft8-table`), the M7 sizes, the checks, roadmap and coverage notes.
