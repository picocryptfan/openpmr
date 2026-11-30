# device-run-1 report

Run 30 Nov 2026 about 01:16 UTC. Stopped at step 1; steps 2-5 not run.

## Set-up check
- `pgrep -x openocd`: nothing. `lsusb`: ST-Link V2 (0483:3748) present.

## Step 1: `run.py probe`
- Exit 2 (guard refused, no retry per brief).
- Printed: `refused: target not answering: Error: init mode failed (unable to connect to the target)`.
- Record: `20261130T011621Z-probe.txt` in `~/Work/pmr171-re/swd/runs/`.
- Settles: the probe is seen by USB but cannot reach the MCU over SWD. Likely causes: radio off or its battery not connected/on, or the SWD lead to header P6 not seated (GND, SWDIO, SWCLK, and target voltage sense).

## Facts for docs
None.

## Next
Owner: check the radio is switched on and the lead sits on P6, then tell the coordinator; rerun steps 1-5 (rows probe, stock-ram, eeprom-cache, verify-app, gpio --label rx).
