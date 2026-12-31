# USB for a virtual PMR-171 in Renode

Two copies of Renode 1.17.1 models, each with one change, so a program on the computer can talk to OpenPMR over the virtual radio's USB-C port. Made for Erwin's (@pe2six) [PMR-171 Test Studio](https://github.com/pe2six/PMR171-Test-Studio).

| File | Copy of | What changed |
| --- | --- | --- |
| `Pmr171UsbOtg.cs` | `USB.DesignWare_USB_OTG` | A start of frame every millisecond. The firmware sends its answers on that interrupt. |
| `Pmr171UsbSerial.cs` | `USB.USB_UART` | At most 64 bytes a packet, one packet a millisecond. A longer packet got lost. |

They keep Renode's MIT licence (`LICENSE.txt`), changes included.

## How they were loaded

Load both files before the platform:

```
include @models/Pmr171UsbOtg.cs
include @models/Pmr171UsbSerial.cs
```

At the end of the platform file (`.repl`):

```
usb2: @ none

usbRadio: USB.Pmr171UsbOtg @ sysbus 0x40080000
    IRQ -> nvic@101

usbSerial: USB.Pmr171UsbSerial @ sysbus
```

Then plug the "cable" in once the firmware runs, and give it a TCP port:

```
sysbus.usbSerial Register sysbus.usbRadio 0
emulation CreateServerSocketTerminal 4321 "usb" false
connector Connect sysbus.usbSerial usb
```

`pty_port.py` turns that TCP port into a serial port and prints its path: `python3 pty_port.py 4321`.

## What was tried

30 Dec 2026, Test Studio 1.3.11 with the released 1.0-beta1-test.16: the program that Dashboard uses to reach the radio, built on the same code as the companion app, read the virtual radio's frequency and mode and tuned it. The app's own window, settings, channels and backups haven't been tried on it.
