# usb-a-wait: nothing plugged into USB-A holds the radio up, and the port always takes the next device

Briefs `usb-a-wait` and `usb-a-mend`, 28 Dec 2026, branch `usb-a-wait` (draft #481), `master` merged in at `8a8454c48` with no conflict. Job 1 of the USB stick (`usb-files-design.md` on branch `usb-files`), its waits only: no stick driver. Tested on a computer. No radio; both firmware builds pass (5d87267e6), so the size is not known.

**Result.** No main-loop pass of the USB-A host waits any more: the 200, 100, 100 and 2 ms a new device needs are counted by the clock over many passes. Any order of plugs and pulls that was tried ends in a port that takes the next device. A keyboard or mouse with long reports is handled.

## Every wait in that code (ovi40-h7), from reading

| Where | Longest before | Now |
|---|---|---|
| `usbh_core.c` a plug: `USBH_Delay(200)`, then the HAL's port reset, `HAL_Delay(100)` | 300 ms, main loop | none: `USBH_WAIT_PLUG`, `USBH_WAIT_RESET` |
| `usbh_core.c` after the reset: `USBH_Delay(100)` | 100 ms, main loop | none: `USBH_WAIT_PORT` |
| `usbh_core.c` after the address: `USBH_Delay(2)` | 2 ms, main loop | none: `USBH_WAIT_ADDR` |
| `usbh_ctlreq.c` the search through a device's description | for good, when a part gives its length as 0 | ends there |
| `USB_StopHost` two flushes: at a pull (interrupt), after a failed request (main loop) | 200,000 looks each, no limit in time | 0.5 ms each; the manual gives eight clocks after the packet under way |
| `USB_StopHost` halting 16 channels; `USB_HC_Halt`, only when the port's queue is full | 1,016 looks; 1,000 looks | the same |
| `USBH_ReEnumerate`: 600 ms | nothing calls it | the same; the test fails if another wait appears |
| Start of the radio, before the main loop: 50 + 200 + 200 ms, and four flag loops of 200,000 looks | 450 ms and the looks | the same |

Before, on the made-up clock, one pass stood still for 300 ms with any device, and with one faulty description it never came back. Now 0 in every case. A keyboard is ready 400 to 600 ms after it goes in.

## A device pulled right after its plug (`27d44bf41`)
In `master` too. From reading the code, and shown on the computer; not seen on a radio.
- **The path.** A plug turns the HAL's "pulled" interrupt off, and only a port that was on and turns off brings it back. The port is on about 0.3 s after the plug, when its reset ends. A pull before that was told to nobody: the host waited for good, skipped the next device's reset, and missed its pull too.
- More ways to the same end: a pull while the main loop stops the host after a failed request; a pull while a step of the main loop writes the host's state. And a device back in before the pull was taken was not seen until its next plug.
- **The mend.** The main loop asks the port itself, a register read or two a pass: is a device in it, and is it on. Each plug starts the 200 ms again. A port not on 100 ms after its reset, or off while a device is read, is taken as a pull. The reset turns the "pulled" interrupt off itself, as a plug does.
- While keyed the gate in `ui_driver.c` is as it was, so nothing new begins in an over. An empty port gives no interrupt, nor does a device put in during an over, except one put back while a reset runs: then the frames below.

## What else changed
- `4a5b69e3e` the waits, and the gate. While keyed, or with an unkey not done, no step runs except three: a keyboard in use, a pull, and (new) the end of a port reset begun in receive, one register write.
- `407213901` the description's loops and room; the keyboard class's memory is cleared, and freed once. `d2e0943a2` the stop's flushes.
- `27d44bf41`, `d9ce0d60d` a keyboard or mouse with long reports is handled.

## Tests
`test_usbhost_wait` now runs the HAL's own port interrupt, its start and stop of a transfer and the port's part of `usbh_conf.c` over made-up registers. What the port does by itself is made up from the reference manual. Three things not known are tried both ways: whether a pull is noted before the port is on, what the "device in it" bit reads in a reset, and whether a reset is itself noted as a pull.
- A keyboard, a stick and a hub, each pulled at every millisecond from 0 to 999, with the next device put in at once, 3 and 150 ms later: 36,000 pulls, no restart of the port. The next keyboard is read each time, 562 ms after its plug at most.
- A pull inside a pass, at each time the code asks the port or the clock for something; a pull and a new plug in an over, at 1,200 moments; out and back in during a reset; a port that turns off by itself.
- Long reports, 21 endpoints, SET_ADDRESS counted, and the port's two reset writes with every flag up.
- One check changed: "pulled out at each of its first 600 ms" wanted the port idle in 3 ms, on a made-up port that told of every pull. By the HAL's own rule it is idle within 105 ms, or 210 ms in a reset.
- `test_usbhost_keyed`: its made-up port now says whether a device is in it. No check changed.
- The older count, 2,714,282, was too high: each case began with the checks of those before it. Fixed.

At `cca967f7f`: `test_usbhost_wait` 6,839,782 checks, `test_usbhost_keyed` 390. At `9c7d88094`, the same firmware code: `test_kbdask` 105, `test_usbkbd` 473, `test_pttover` 1,939, `test_pttend` 9,735, none failed. ARM syntax check, both images: 25 files, 0 errors. TX tick check: ok. 22 broken copies of the mend, one change each: all 22 failed a test (17 by the test as at `d9ce0d60d`, the other 5 by the cases added in `9c7d88094`). Not run: the full suite, the firmware build, the radio.

## For the second reader, transmit
1. The gate, `UiDriver_UsbHost`. A key-up can fall inside a new device's 400 ms, which it couldn't before. A reset under way then ends during the over, and the port starts its 1 ms frames.
2. **What those frames cost a PTT edge: worked out, not measured.** The port's interrupt and the PTT pins share priority 14, so an edge waits for one run of it at most. A run with only a frame to count is about 150 instructions and 22 looks at the port's registers (read off the compiled code). What a look costs is not known. If it were 50 cycles, a run would be 3 µs, and at 100 cycles 6 µs, once a millisecond: under 1% of the time. The audio (priority 0) goes before it. A keyboard in use costs that today.
3. A pull's interrupt runs `USB_StopHost`: two flushes of 0.5 ms at most, and 1,016 looks (0.13 ms at 50 cycles, 0.25 ms at 100). A PTT edge in that moment waits 1.3 ms at most by the same sum, and 1.9 ms when the interrupt and the main loop both see the pull (the figure the tests assume for a look, not measured). Before, the flushes had no limit in time.
4. A keyboard in use: its TAB and A-CALL path is untouched, and a pull still ends its over by `gState` in the interrupt, before any pass.

**Left as it was.** A device that answers nothing is asked again without end in receive, each time without a wait. One that is always busy brings an interrupt per try; that load is not known (row 4).

## Rows for the radio (the owner's hand at the port; all receive only except 6)
Read `run.py cpu-idle` (longest main-loop pass since the start) before and after each row.
1. Nothing in the port, 5 minutes. Note the longest pass.
2. A keyboard in, type, out, ten times. It types each time; the longest pass is not 100 ms or more longer.
3. A stick, then a hub, a mouse, a game pad and a phone. The same, and a keyboard works after each.
4. With each still in: the free processor time against row 1.
5. In and out as fast as you can, twenty times, then a keyboard: it types, with no restart.
6. With you there, lowest step, a ham band, under the TX rules: PTT held, a keyboard plugged in, PTT let go. TX ends at once and the keyboard works after. Then PTT pressed right after the plug, the same.
