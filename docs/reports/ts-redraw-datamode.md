# ts+0x5e and ts+0x5d3: two TransceiverState flags, resolved (static, V3.7.6)

Addresses here are running addresses of the V3.7.6 image, which is written at `0x08020000`; the `ts` base is `0x2403e784`. The field offsets are the same ones the V3.7.2 stock reports use (same struct); only the image base differs. Read in the code, not checked on a radio.

Two `ts` bytes the stock reports see written but leave unexplained.

## ts+0x5e — "redraw the main screen" request

A one-byte UI housekeeping flag, not tuner-specific. `0` = main screen current and idle; `1` = a redraw is pending; `2` = transient, set only while a dialog window is opening.

- Set to `1` by ~20 window/dialog togglers when a dialog closes, and by the tune step `x_Tuner_Tune` on exit (`strb [ts,#0x5e], 1` at `0x0805e0a6`) — the V3.7.6 point `tuner-stock-read` quoted as "meaning not known".
- Consumed by the main-task loop `UiDriver_TaskHandler_MainTasks`: it reads the byte at `0x0805a6ec`, `cmp #1`, and calls the main-screen redraw `0x08054eb4`, which clears the byte back to `0` (`strb [ts,#0x5e], 0` at `0x08054f8c`).
- A higher-priority task skips the background DSP/NR pass on any cycle where the byte is non-zero; the battery readout refreshes only when it is `1`.

So the tuner (or a closing dialog) setting it to `1` is asking the UI loop to repaint the main screen — nothing tuner-specific. This is also the `ts+0x5e` that `save-trigger` and `radio-trace` saw written without an explanation.

## ts+0x5d3 — DATA/DIGI mode active

A boolean: the user's logical mode is the virtual DATA/DIGI mode (mode code 7, shown as **FT8** or **SDR**), which is demodulated on USB.

- `UiDriver_SetDemodMode` (`0x080558f4`): if the requested mode is 7 it calls the data-mode enter helper and sets the flag to `1` (`0x0805595e`), then forces the real demod to USB; if the flag is set and the new mode is not 7 it clears it (`0x08055970`). `x_Radio_SetVfoModes` (`0x08055760`) mirrors this.
- `UiDriver_DisplayDemodMode` (`0x0805100c`) reads the flag (`0x0805103a`) and, with the real demod on USB, labels the mode **FT8** or **SDR** rather than USB.
- The tune-carrier helper stores mode 7 (not the real USB demod) into the saved mode while this flag is set — the behaviour `tune-strobe` noted — so a tune started from DATA mode comes back to DATA, not plain USB.

The strings `FT8` and `SDR` are both in the image. This only names the flag; the digital protocols themselves are the module's.
