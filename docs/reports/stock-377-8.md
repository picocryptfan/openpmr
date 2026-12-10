# stock-377-8: the loader's range rule, Mic/Line Select's codec writes, CAT 0x45 (10 Dec 2026)
Brief `docs/briefs/stock-377-8.md`, branch `stock-377-8`. Static: V3.7.2 the SWD backup's app and boot part (sector 0), V3.7.7 `FW-NEW.bin`, through `tools/stock-ana.sh` listings in scratch (deleted). Fork read at `4db98088`.
Brief against docs: the brief has the range rule unread, but `docs/reports/usb-update.md` already traced it in the same sector 0; § 1 is a cross-check.

## 1. The loader's range rule (high; matches usb-update)
- `0x08002a80` opens `0:FW-NEW.bin` (string at `0x0800e06c`), takes the size from the file object +0xc and refuses above `0x1E0000` (error 3, `0x08002aa8`) before erasing. `0x080027bc` erases from the sector of `0x08020000` to the sector of `0x08020000`+size-1 (`0x0800262c` looks each up in the table at `0x0800e1f8`: 16 sectors of 128 KB from `0x08000000`; -1 outside), error 7 on a failure. `0x08002a00` then reads 0x8000-byte chunks and writes 32-byte flash words from `0x08020000` up; its write helper `0x080027b0` returns 0 always, so error 6 never comes.
- No other check: no checksum, header, version or model in `0x08002a80`/`0x08002a00`. Before a jump, only the stack word in `0x24000000`-`0x24100000` (`0x0800268c`).
- Start: the update routine `0x08002bfc` runs when the boot's USB state byte `0x240009b4` is 2 (`0x080031f0`); `0x080018a2`-`0x080018b6` sets it to 3, 2 or 1 by an event id (5, 2, other). Inference: ST's USB-host user callback (2 class active, 5 disconnection). RAM word `0x38000000`: `0x99` ROM bootloader, `0x66993300` straight to the app (`0x080031a4`-`0x080031dc`), `0x55` written before the reset at the end (`0x08002c76`).
- What it means for a file: above `0x1E0000` bytes nothing is erased. Below, size alone sets the range, from sector 1: over `0x120000` bytes it erases sector 10 (our config store), over `0x160000` sectors 12-13 (our channel store), over `0x1A0000` sector 14 (the stock's user store), over `0x1C0000` sector 15. Never sector 0.
- Ours: `tools/make-update.py:20` refuses an image past `0x08140000` (sectors 1-9), as the linker allows (`uhsdr/mchf-eclipse/linker/arm-gcc-link_h7_pmr171.ld:9`-`:10`, 896 KB + 256 KB). `tools/build-twice.sh:29` runs it. `tools/release-files.sh:20` checks only below 1,703,936 bytes: that keeps sector 14, not 10-13. Needed: nothing for the image; for review, release-files.sh's bound could be `0x120000` (1,179,648) like make-update (tooling, not changed here).

## 2. Mic/Line Select's codec writes (V3.7.7, high)
- `0x0803613c` is UHSDR's `Codec_SwitchTxRxMode` (fork `drivers/audio/codec/codec.c:458`-`:497`), same order and values. First reg 2 (headphone) to 0 (`0x08035f58`) and `0x08036030` (line out). RX: reg 0 = 0x100 (line-in gain 0, both channels), reg 4 = 0x12 (DAC, line in, mic muted), reg 6 = 0x62 (mic, oscillator and clock out off).
- TX: if `0x08045ad4()` is nonzero, `0x08035f7c` = `Codec_TxSidetoneSetgain` (`codec.c:509`): reg 2 from ts+0x21 and the float at ts+0x44 (by the fork: sidetone gain and frequency). Else MIC (0): `0x08035ef8` = `Codec_SwitchMicTxRxMode` (`codec.c:366`-`:393`): gain ts+0x138 over 50 gives reg 4 = 0x15 (mic, boost) and ts+0x134 = (gain-35)/3, else reg 4 = 0x14 and ts+0x134 = gain. Other sources: `0x080360d0` → `0x08035eb8`: reg 0 = 0x100 | ts+0x138[source] (`Codec_InGainAdj`, `codec.c:655`-`:668`).
- Correction to stock-377-7 § 3: DIG I/Q (2) is not skipped. `0x08036180`-`0x0803618c` is UHSDR's always-true `!= TX_AUDIO_DIG || != TX_AUDIO_DIGIQ` (`codec.c:489`) with the stock's numbers 1 and 2, so DIGITAL, DIG I/Q and CODEC all get reg 0 from their own gain slot.
- `0x080360e0` = `Codec_PrepareTx` (`codec.c:405`-`:430`): reg 0 = 0x100; with the mic in use, reg 4 = 0x12 and reg 6 = 0x60.
- Register names: the fork's WM8731 defines (`codec.c:40`-`:94`); the chip is WM8731-class only (`docs/hardware-reference.md:218`).
- Ours: the same fork functions (no codec TX copy under `firmware/`: a search for `Codec_SwitchTxRxMode` and `Codec_LineInGainAdj` found none). Per source the writes match: MIC alike; the stock's 1, 2, 3 and ours' 1-4 all through reg 0. Needed: no codec change. Not checked in either: the gain slots' range (reg 0 is volume in bits 0-4, mute in bit 7, so a gain over 31 sets more than volume).

## 3. CAT 0x45: R0 bits 14-16 (code medium; meaning not known)
- The chip is not named: `docs/hardware-reference.md:214` lists an unknown fractional-N synthesizer (low). By the brief's rule the bits' meaning was not looked up; no register map source is known.
- Stock, same shape in both: V3.7.2 `0x080587f2`-`0x08058808`, V3.7.7 `0x08058b80`-`0x08058b96`. A byte (+0x51a of `0x2405d3a0`, V3.7.2; ts+0x516, V3.7.7) goes through `0x0804d6d2`/`0x0804dc3e` with bounds 0 and 7 (a clamp: inferred from the arguments and V3.7.7's first compare), is stored at obj+0x23 (`0x2405d208`/`0x2403e608`), then `0x0806b7f8`/`0x0806c918` is called; R0 is built 0xce bytes into each (`0x0806b8c6`-`0x0806b8d4`, `0x0806c9e6`-`0x0806c9f4`), so the new value goes out at once (inference). That the V3.7.7 site is case 0x45 is inferred from the shape, not read from its case table.
- Ours: bits 14-16 are 0 (`firmware/spipll/spipll.c:129`-`:130`), the stock's start-up value; 0x45 is echoed. Needed: nothing now (no stock menu sets it, stock-377-5 § 4; unknown bits to an unknown chip). Once the chip is known: a 0-7 field in spipll's R0 and a CAT hook that sets it and re-tunes.

## Checks
No code changed: no build, no host test. Nothing from `vendor/` or `swd/` committed. Listings and image copies in scratch, deleted.

## Left
- § 2: the gain slots' range. § 3: the LO chip (`docs/hardware-unknowns.md`), then the bits; V3.7.7's case table for 0x45.
- Next: coordinator review; release-files.sh's bound for the next review.
