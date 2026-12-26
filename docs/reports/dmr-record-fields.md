# dmr-record-fields: the channel record's DMR block, separated (static, V3.7.6)

Code addresses here are running addresses of the V3.7.6 image, which is written at `0x08020000`. RAM addresses are real. Read in the code, not checked on a radio.

`docs/stock-firmware.md` had the channel record's DMR block (+0x4C-0x65) as "the two u32 DMR ids (own and call, order unknown)" with "colour codes, slot, call format, group and encryption ... among the bytes, not separated". Reading the V3.7.6 image separates the bytes and settles the id order.

## The structure

The live channel array is at RAM `0x24018d50`, stride `0x74` per channel (this is the record counted as `block + 0x24 + 0x74·n`). Its DMR block runs +0x70-0x89 in that array, which is this record's +0x4C-0x65 a fixed +0x24 along. Three of the row's own anchors line up under that one shift: the "+0x5E default 0x50" is where the apply path stores 0x50 as the default (record +0x82 in the array); the "+0x60" is a 32-bit word written from two big-endian message bytes (+0x84); the "+0x65 valid flag" is the last byte (+0x89). The applied/live copy at `0x24018d50 + 0x1c000` is the same block's `0x1C62C-0x1C645` defaults region.

## The fields (record offsets)

- +0x4C call type
- +0x4D colour code TX, +0x4E colour code RX
- +0x4F slot
- **+0x50 called/target id** (u32; big-endian in the 0x43 message, stored as a native word)
- **+0x54 own id** (u32; big-endian in the 0x43 message, stored as a native word)
- +0x58 mode / CH_TYPE
- +0x59-0x5B sub-tones / squelch
- +0x5E a System byte (default 0x50)
- +0x5F encryption on/off
- +0x60-0x63 encryption key (a 32-bit word; the two key bytes from the 0x43 message in the low half, upper half 0)
- +0x64 repeater mode
- +0x65 valid flag

## The id order

The CAT 0x43 handler (`0x0805904a`) calls a record-writer (`0x080566a8`). It reads each id as four big-endian bytes from the message (`0x0803c358`) and stores it with a plain `str` (a native word) into +0x50 and +0x54; the key is the same, two big-endian message bytes stored as a native 32-bit word (`str.w`) at +0x60. So the record holds native integers, and the big-endian order is only the message's. The apply path `x_Channel_ApplyDmrFields` (`0x080540d0`) then routes the ids: the +0x50 id goes to `x_Dmr_SetTargetId` (the called/target), the +0x54 id to `x_Dmr_SetOwnId` (own). Read in the code (the two `bl` sites and the offsets they load). So it is called first, own second — the reverse of the "own and call" the row guessed.

## Encryption

The field at +0x5F turns encryption on and +0x60 holds the key, which is passed to the module. That is all this notes; the scheme itself is the module's and isn't examined here.
