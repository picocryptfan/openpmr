# build-tidy report

Branch `build-tidy` here and in the fork. Written 30 Nov 2026.

## Items

1. Mismatch: fork commit FORK1. `Pmr171Vox_Holding` and `Pmr171Vox_Locked` return `int` in `pmr171_vox_glue.h` and `.c`. Before: the glue defined it with UHSDR's `bool` (an int, 0 or 1); `radio_management.c` (PTT handler) read that int; `pmr171_ft8_glue.c` includes `fx.h` (stdbool) first, so it declared `_Bool` and read the low byte. After: all three read the same int, 0 or 1; `== false` and `||` give the same results. `Locked` (read by `ui_menu.c` as UHSDR bool) changed too, so the header holds no `bool` across the boundary.
2. Objects: fork commit FORK2. After the object list is made, every `$(PMR171_FW)/*.o` maps to `build-fw/*.o` (link order kept), with its own rule writing `.d` beside the object there; `clean-firmware` removes `build-fw/`, so a config change leaves nothing stale. `build-*/` is already in the fork's `.gitignore`.
3. Baseline: pending.

## Next

Host checks, then the five builds, then the baseline.
