# broadcast-fm: the RADIO chip as a broadcast FM receiver, with seek and presets

Brief `docs/briefs/broadcast-fm.md`. No device, no `openocd`, no flashing. Written 30 Nov 2026 UTC.

## Commits
- Here (`broadcast-fm`): see below as they land.
- Fork (`broadcast-fm`): see below as they land.

## Brief against the code
- There is no separate expander allow-list in the image: the TX-side mask in `firmware/expander` is the gate (exp 0 bits 10 and 14 are not TX-side; exp 5 bits 9 and 13 are). So the FM source bits got a hold of their own there (`expander_fm_audio`), the way `expander_rx_band` frees the band bits.

## Items
1. `firmware/fmchip` + `firmware/test/test_fmchip.c` (8 groups): power-up, tune, seek, volume and power-down writes in order; id check (5 bad ids, no write); seek found, seek failed (SF), a stop below 87.5 MHz, no STC (timeout); only 0x11 on the bus; clamping and band-end wrap; RSSI and stereo; bus failures give up after 20 in a row and then stay silent; the audio table; the expander hold; the import table takes neither 32 nor 33.

## Next
Fork glue (item 2), audio switch and TX refusal (3), settings and menu (4), hardware-reference line (5), builds and checks.
