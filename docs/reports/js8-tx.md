# js8-tx: JS8 sending on the radio, through the TX check

Here `js8-tx` from `c8e1713`; fork `js8-tx` from `883d47a8`. No device calls, no ARM builds.

## Items

1. **Sending** (in progress): `firmware/js8/js8_run.[ch]`, a JS8 controller with fx_run's cases and stop numbers (fx_run itself is tied to the FT8 sequencer, so it is left unchanged). `test_js8run` 88 checks, 0 failed.

## Next

- The link types, the glue, the screen.
