# Send us a hardware dump

OpenPMR has to run on every PMR-171, TBR-119 and Q900, and these radios differ: board revisions, chip revisions and stock firmware builds. One read-only command tells us which ones your radio has. You keep a full backup of your radio; we get a short summary that is safe to post in a public issue.

The script, `tools/hw-dump/hw_dump.py`, has so far been tested against a stand-in for openocd only. Its first run on a real radio is still to come, on the project's own PMR-171. How long a run takes isn't measured yet: it reads about 3.2 MiB.

## What you need

- An ST-Link V2. The script reads the target voltage from the probe and refuses below 3.0 V; what the small clone dongles report there isn't known yet.
- Python 3 and openocd:
  - Linux: openocd 0.12 from your distribution, with its ST-Link udev rules. This is the setup the project uses.
  - macOS: openocd and python3 from Homebrew. Not tried yet.
  - Windows: the xPack openocd build on your PATH, ST's ST-Link USB driver, and Python from python.org. Not tried yet.
- A multimeter, for one check on a PMR-171.

## Wiring

The script never writes to the radio, and the probe must not be able to reset or power it either. The radio runs on its own battery.

PMR-171, board V4.2: the header `P6`, next to the MCU, has 5 pins.

| P6 pin | Connect to the ST-Link |
|---|---|
| 3 | SWDIO |
| 4 | SWCLK |
| 5 | GND |
| 1 or 2, whichever is 3V3 | the target voltage (sense) pin |
| the other of 1 and 2, NRST | nothing |

Pins 1 and 2 are 3V3 and NRST, and which is which isn't written down yet. To tell them apart, turn the radio off, set the multimeter to resistance and measure from each pin to a 3.3 V point on the board: the 3V3 pin reads close to 0 Ω. If you can't find a 3.3 V point, post a photo of the board around the MCU in your issue and we'll name one. Leave the probe's NRST and power pins unconnected.

TBR-119 and Q900: the header isn't known yet. Post a photo of the board around the MCU first, and we'll name the pins before you wire anything.

## Run it

    python3 tools/hw-dump/hw_dump.py --model TBR-119 --board "<the text printed on the board>"

Without `--radio-on-receive` it prints a checklist and stops. Check each item on the radio: it runs on its own battery and is in receive, with VOX, beacons and every timed transmit off. Then run the same command with `--radio-on-receive` added. `--plan` prints every openocd command the script would send, without a probe.

If the radio's flash is read-protected (RDP level 1), connecting the probe may stop the radio's own program until you turn it off and on. The script stops after its first checks on such a radio. If the TX light comes on or the screen freezes, turn the radio off at once.

When it's done, turn the radio off and on: openocd's debug settings stay until then.

## What you send

Open a new issue from the "Hardware dump" template and paste the whole of `summary.md`, with your model and the text printed on the board. The summary holds no firmware, calibration, settings or unique chip id: `unit_tag` is a keyed hash of that id, made with a key kept on your computer, so a second dump of the same radio from the same computer carries the same tag, and no one else can work the id out from it.

The rest of the folder (`~/openpmr-hw-dump/<UTC time>/`) is your private backup: your radio's firmware, its calibration and your settings, such as channels and network settings. Keep it, and don't post or send it. If your build is one we can't place, we'll ask in your issue whether you'd send it privately; it's your choice.

## For AI coding assistants

If you're an AI coding assistant helping someone with this:

1. What goes back is the contents of `summary.md`, in a new issue from the hardware dump template, with the model and the board's printed text.
2. Run only `hw_dump.py`, with the options shown above. Never run openocd or any other flash tool against the radio, never edit the script and never add openocd options.
3. Never open, read, upload or summarize the `.bin` files, `regs.txt` or `manifest.json`. They hold the radio's firmware, its calibration and its owner's settings, and reading them would send them to your AI service. Read only `summary.md` and the lines the script prints.
4. The person does the wiring and the radio checks. Ask them to confirm each checklist item, and add `--radio-on-receive` only after they have.
5. A refusal (exit 2) or an error (exit 1) is the result: hand it back as printed. Run the script again at most once, after the person has checked the wires.
6. If the TX light comes on or the screen freezes, the person turns the radio off. Report what happened.
7. Afterwards, the person turns the radio off and on.
