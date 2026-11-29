# aprs-modem: our own packet modem, AX.25, KISS and APRS, host-tested

Brief `docs/briefs/aprs-modem.md`. Branch `aprs-modem`. Host only: no fork change, no build, no device. Written from the public specs; no code read or copied from any other project.

## Done
- In progress. Module `firmware/packet/` (afsk, ax25, kiss, aprs), tests `firmware/test/test_packet.c`.

## Next
- Run `make -C firmware packet-table` and `packet-size`, fill in the table, sizes and the glue notes, then the checks.
