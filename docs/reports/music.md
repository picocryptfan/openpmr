# music: the MUSIC app

Job `music`, branch `music` in both repositories. Brief `docs/briefs/music.md`. Running record; final text at the end of the job.

## Done
- `firmware/musicapp/` (a37f1e05): keys, volume per family, the end (`mu_end`), screen rows; `firmware/test/test_musicapp.c` in `make test`.
  Fails with code taken out: `mu_end`'s close call (17 fails), family A's x 2 (1), the knob-press toggle (1).

## Next
- Fork glue: the screen in `pmr171_uiapps_glue.c`, the end on TX requests in `radio_management.c`, the PTT press flag, then panelsim and the checks.
