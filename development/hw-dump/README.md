# Send us a hardware dump

OpenPMR has to run on every PMR-171, TBR-119 and Q900, and these radios differ: board revisions, chip revisions and stock firmware builds. One read-only command tells us which ones your radio has. You keep a full backup of your radio; we get a short summary that is safe to post in a public issue.

The script, `development/hw-dump/hw_dump.py`, ran on a real radio for the first time on 8 Dec 2026, the project's own PMR-171: it took about 35 s with an ST-Link V2 at openocd's default clock, reading about 3.2 MiB. That was the version before a review's fixes; the fixed version has run against a stand-in for openocd only.

## What you need

- An ST-Link V2. The genuine one from ST comes in a plastic case with a 20-pin ribbon connector, and its target voltage pin only senses the radio's voltage. The small clone dongles look like a USB stick with a 10-pin header, its pins named on the case. They have no sense pin: the pins named 3.3V and 5V are power outputs. On a clone, leave its 3.3V and 5V pins unconnected, or the probe powers the radio from USB.
- Or a SEGGER J-Link, with `--probe-type jlink` added to the command. Its VTref pin goes to the radio's 3V3 as the sense wire; it reads the radio's voltage there and does not power the radio. The J-Link path has run against a stand-in for openocd only, not yet on a radio. On Linux, openocd needs its J-Link driver and udev rules for SEGGER's USB vendor ID `1366`. The J-Link EDU Mini is sold for non-commercial use under SEGGER's terms; check them for your own case.
- The script reads the target voltage from the probe and refuses below 3.0 V. What a clone reports with nothing on its 3.3V pin isn't known yet. If the script refuses for the voltage, stop there and post a photo of the dongle in an issue; never connect the clone's 3.3V pin to get past it.
- Python 3 and openocd:
  - Linux: openocd 0.12 from your distribution, with its ST-Link udev rules. This is the setup the project uses.
  - macOS: openocd and python3 from Homebrew. Not tried yet.
  - Windows: the xPack openocd build on your PATH, ST's ST-Link USB driver, and Python from python.org. Not tried yet.
- A multimeter, for one check on a PMR-171.

## Wiring

The script never writes to the radio, and the probe must not be able to reset or power it either. The radio runs on its own battery.

PMR-171, board V4.2: the header `P6`, next to the MCU, has 5 pins.

| P6 pin | Connect to the probe |
|---|---|
| 3 | SWDIO |
| 4 | SWCLK |
| 5 | GND |
| 1 or 2, whichever is 3V3 | a genuine V2's target voltage (sense) pin; a J-Link's VTref; on a clone, nothing |
| the other of 1 and 2, NRST | nothing |

Pins 1 and 2 are 3V3 and NRST, and which is which isn't written down yet. To tell them apart, turn the radio off, set the multimeter to resistance and measure from each pin to a 3.3 V point on the board: the 3V3 pin reads close to 0 Ω. If you can't find a 3.3 V point, post a photo of the board around the MCU in your issue and we'll name one. Leave the probe's NRST and power pins unconnected.

TBR-119 and Q900: the header isn't known yet. Post a photo of the board around the MCU first, and we'll name the pins before you wire anything.

## Run it

    python3 development/hw-dump/hw_dump.py --model TBR-119 --board "<the text printed on the board>"

Without `--radio-on-receive` it prints a checklist and stops. Check each item on the radio: it runs on its own battery and is in receive, with VOX, beacons and every timed transmit off. Then run the same command with `--radio-on-receive` added. `--plan` prints every openocd command the script would send, without a probe. With a J-Link, add `--probe-type jlink` to every one of these commands.

On macOS and Windows, and when you run a copy of `hw_dump.py` without the rest of the repository, set `OPENPMR_REAL=1` for the command that reads the radio. There the script can't tell whether one of the project's own tests started it, and it starts openocd only when you say the radio is real.

If the radio's flash is read-protected (RDP level 1), connecting the probe may stop the radio's own program until you turn it off and on. The script stops after its first checks on such a radio. If the TX light comes on or the screen freezes, turn the radio off at once.

The script writes nothing to the radio, but openocd does when it connects, as it does for any debugger: it turns on the chip's debug logic (DHCSR.C_DEBUGEN and DEMCR.TRCENA), clears the core's breakpoint and watchpoint units, and sets bits in DBGMCU for debug clocks, debug in low-power modes, watchdogs held while halted, and trace. While the debug logic is on, a breakpoint instruction in the radio's own program would stop it; whether the stock program has one isn't known. These settings stay until the radio loses power, so when the script is done, turn the radio off and on: a power cycle clears them.

## What you send

Open a new issue from the "Hardware dump" template and paste the whole of `summary.md`, with your model and the text printed on the board. The summary holds no firmware, calibration, settings or unique chip id: `unit_tag` is a keyed hash of that id, made with a key kept on your computer, so a second dump of the same radio from the same computer carries the same tag, and no one else can work the id out from it.

The rest of the folder (`~/openpmr-hw-dump/<UTC time>/`) is your private backup: your radio's firmware, its calibration and your settings, such as channels and network settings. Keep it, and don't post or send it. If your build is one we can't place, we'll ask in your issue whether you'd send it privately; it's your choice.

## For AI coding assistants

If you're an AI coding assistant helping someone with this:

1. What goes back is the contents of `summary.md`, in a new issue from the hardware dump template, with the model and the board's printed text.
2. Run only `hw_dump.py`, with the options shown above. Never run openocd or any other flash tool against the radio, never edit the script and never add openocd options.
3. Never open, read, upload or summarize the `.bin` files, `regs.txt` or `manifest.json`. They hold the radio's firmware, its calibration and its owner's settings, and reading them would send them to your AI service. Read only `summary.md` and the lines the script prints.
4. The person does the wiring and the radio checks. Ask them to confirm each checklist item, and add `--radio-on-receive` only after they have.
5. A refusal (exit 2) or an error (exit 1) is the result: hand it back as printed. The script prints the home folder as `~`; if the person chose a folder outside it with `--out`, take their user name out of that path first. Run the script again at most once, after the person has checked the wires.
6. If the TX light comes on or the screen freezes, the person turns the radio off. Report what happened.
7. Afterwards, the person turns the radio off and on.
