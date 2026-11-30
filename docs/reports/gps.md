# gps: position, grid and UTC from the radio's GPS

Brief `docs/briefs/gps.md`. Branch `gps` here and in the fork. Running record; final form at the end of the job.

## Items
1. `firmware/gps` (NMEA GGA, RMC, VTG from GP, GN, GL, GA, BD, GB; checksum checked; stale after 3 s; grid to 4, 6, 8; `$PCAS03`): `build/test_gps` ok. Coordinates round to the nearest 1e-7 degree (truncating put 11 deg 31.000 min E one extended square off).

## Next
- Item 5 (link type 0x99) in `firmware/oproto`, then the fork glue (items 2-4).
