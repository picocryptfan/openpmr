# tuner: report (roadmap 25)

Branch `tuner` from master 42fa23e. Static trace only, no device.

## Trace (item 1)
- Relays: 20 latching relays on expanders 5 and 6 (AT_U8, AT_U3), coil codes on exp 6's three 4-bit groups, written only where the wanted position differs (high). 4-11 inductors, 12-19 capacitors (values high, units a guess), 0-3 the configuration in four patterns, bypass the first (high; sides a guess). `docs/hardware-reference.md`, Tuner relays.
- Search: each inductor alone, keep the best; then capacitors added one by one from each start, kept when better; stop at the first reading under VSWR-TUNER; about 44 readings at most (medium). Reading: 30 ms settle, 20 samples averaged (high).
- No match: keeps the best or bypasses, and writes the band trim as limit/SWR, so the meter shows the limit (medium-low). Ours must not.
- Saved: RAM only, lost at power-off (medium). Auto trigger: none on SWR; VSWR-TUNER is only the accept limit (medium). Carrier keying: not read (low).

## Next
- Core and tests (item 2-3), then TUNER_STATE (item 4).
