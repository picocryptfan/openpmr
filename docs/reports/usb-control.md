# usb-control: control from the USB cable, every decoder from a client

Brief `docs/briefs/usb-control.md`, with the coordinator's two changes of 10 Dec 2026 (the owner: default Allow; control kept through a restart). Branch `usb-control` in both repositories.

## Done
- **USB control** (Links group, store id 817, item 0x4000 + 817): "Ask on the radio" or "Allow". Default `OPCTL_USB_DEFAULT` at `firmware/opctl/opctl.h:26`, now `OPCTL_USB_ALLOW` (flip to `OPCTL_USB_ASK` in that one line). `opctl_usb_control()` is set each pass by the glue, port 0 (USB) alone; Bluetooth keeps the prompt. Still one port at a time (busy), still the 10 s hold-off after a take-back, still every TX rule (the TX check is untouched). Saved in the store like any setting (ui_configuration.c entry, id 817; `EEPROM_FIRST_UNUSED` 818).
- **On the screen**: the status strip shows "USB CTL" or "BT CTL" while a client holds control (checked on the strip's once-a-second clock tick).
- **Every decoder from a client**: a settings row "Mode" (item 0x1031, Modes group) does what the Mode key does, so each decoder comes on with its mode: CW (with the CW decoder row 404), RTTY, PSK31, FT8, FT4, JS8, Olivia, NavTex, DSC, Feld Hell, APRS and packet, SSTV, WeFax, WSPR, FreeDV. `docs/protocol.md` SET_VALUE row. The web app has a "Decoder mode" list beside Mode. `tools/rx-trial.py` takes `--decoder MODE=<name>`.
- **After a restart**: the web app (`relink.js` `rejoin`) and `tools/rx-trial.py` (`regain`) open the link again and send CONTROL by themselves; on Allow the radio grants it at once.
- Stock-style CAT frames (A5 CAT): nothing here touches them; their path never asks opctl for control.

## Tests (each fails with its line out)
- `test_opctl` usb_control: Allow on USB granted at once; Ask prompts; Allow on another port prompts; busy while another port holds it; hold-off after a take-back. Mutations: `c->usb &&` out 3 fails, the setting test out 3, the grant out 9, `held_elsewhere` out 2.
- `test_settings`: a fresh store comes up Allow at id 817; the Mode row's 20 choices match `uk_mode_name` (20 fail with the compare broken). The store-id bound moved from 814 to 818 for id 817.
- web `relink.test.js` rejoin (5 tests; each of its 3 lines out fails 2, 2, 1); `oproto.test.js` the Mode row's names against settings.c.
- `tools/test-rx-trial-regain.py`: regain asks with CONTROL once the port is back, gives up at its cap (fails with control=False).

## Next
Build both images, flash, device rows (control at once, decoder rows, restart row), full checks, then fill in below.
