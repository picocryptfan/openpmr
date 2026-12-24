# stock-376-pa-bias: "PA Bias" `ts+0x22` is stored, set from PRE PA Bias, and read only by its menu item (static)

Independent static RE of a stock image (UHSDR ForQ900-H7-V6-171, **V3.7.6**), contributed from outside the project. No device run; described in words, no stock listings. Addresses are running addresses of that V3.7.6 image (it is written at `0x08020000`; `ts` = `0x2403e784`). They sit a few kB from the SWD backup's (pa-study's channel 1 routine `0x08045590` is `0x08045d88` here); the `ts` offsets and the store ids carry over. Confidence: static, V3.7.6: read in the code, not checked on a radio; meanings are inferred. For hardware-unknowns row 54 and `pa-study` § 1.

## 1. What loads it

The settings table has an entry for `ts+0x22`: store id 7, default 40, range 0-70, one byte (`0x080e8474`). It is loaded and saved with the other settings. The next two entries are ids 478 (`ts+0x24`, default 20, 0-30) and 479 (`ts+0x25`, default 20, 0-50), the two stored PRE PA Bias values of `pa-study`'s table.

## 2. The code writers: the power range switch and the start-up defaults

The start-up defaults routine (`0x08096ab4`) writes 40 to `ts+0x22` (`0x08096b8e`), the same as the store default. Besides that, one routine (`0x0804d2cc`) writes it. It returns at once when its first call (`0x08046670`, given the band and the range) returns 0, and otherwise acts only on a change of the range byte `ts+0x128` against the last range it saw (`0x24000567`):

- to range 0: it keeps the current PRE PA Bias as range 1's (`ts+0x24`), loads range 0's (`ts+0x25`) into `ts+0x23`, and sets `ts+0x22` to the same value;
- to range 1: it keeps the current one as range 0's (`ts+0x25`), loads range 1's (`ts+0x24`) into `ts+0x23`, and sets `ts+0x22` to it x 40 / 30 (0-30 becomes 0-40).

It then re-runs the HF DAC channel 2 routine (PRE PA Bias), the channel 1 routine (`0x08045d88`, the one `pa-study` read, which reads `ts+0x27`) and one more (`0x0804b498`), and redraws the menu if it is shown (`ts+0x58`). Its only caller is the range toggle (`0x08057454`: it steps `ts+0x128` and passes the band `ts+0xab` and the new range), which is called from five places. One is CAT 0x2C's case (`0x08058d44`, from the dispatcher's jump table), the one `bw-cat-trace` describes (a compare with the range, the lock `ts+0x5d`, the TX check): the call at its end is this toggle. So 0x2C does switch the power range, as `bw-cat-trace` guessed.

## 3. The only readers: menu item 133

The two loads of `ts+0x22` (`0x08042fb0`, `0x08042fc0`) are menu item 133 in UHSDR's menu routine (`0x08040a60`): it shows the value (in another colour below 20) and edits it 0-70. The edit is offered only when `ts+0x142` (the tune carrier flag, `stock-firmware.md`) is set, `ts+0xaf` (the TX state, protect-trace-4) is 1, or the factory flag `ts+0x5a` (CAT 0x65) is set. After an edit it runs the channel 1 routine, which does not read `ts+0x22`. No other instruction loads it: no other literal points at it (one in the menu item, one in the settings table), and nothing loads the halfword or word around it.

So no output takes `ts+0x22` in this image (inferred from the readers above): it is a stored number, shown and edited in menu 133, set to 40 by the start-up defaults and reset from PRE PA Bias at each range switch.

## How the menu is reached

The menu flag `ts+0x58` is set in one place (`0x0804bdd4`), called from one branch (`0x08059af8`) of the MENU key's short-press handler on the main screen (`0x08059a50`, the short-press entry for key code 10 in the main screen's key table at `0x080ea550`; `keys.md`: code 10 is F9/ENTER MENU). The handler first needs `ts+0x60` bit 7 set and `ts+0x64` clear, then the state value 10; that branch then needs the factory flag `ts+0x5a` set and `ts+0x5b3` clear. `0x0804bdd4` does nothing in channel mode (`ts+0x22b` set, `cat-unknown` 0x42) or when the menu is already open. The branch closes the open emWin window and enters UHSDR's menu (inferred from the calls). So, inferred and not tried: after CAT 0x65 = 1, MENU opens UHSDR's menu, where item 133 can edit `ts+0x22`.

## Not known

- What `ts+0x60` bit 7, `ts+0x64`, `ts+0x5b3` and the state value 10 stand for.
