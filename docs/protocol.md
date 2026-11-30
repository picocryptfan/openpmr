# The open protocol, version 1.1

Written 29 Nov 2026 (open-protocol). One framed, versioned protocol between the radio and our apps (the web app first), with the same bytes on USB serial (CDC-ACM), Bluetooth SPP and the LAN, where each frame rides in one binary WebSocket message. The stock CAT (A5 A5 frames) stays beside it on the same ports, for Hamlib, PanCAT and the stock PC software. Plan: [link plan](link-plan.md), roadmap 51 and 75. Code: `firmware/oproto` (the radio's side) and `pmr171/pmr171/oproto.py` (a client codec). Both test against `firmware/oproto/vectors.json`; the web app's codec reads the same file. Version 1.1 (channels-proto, 29 Nov 2026) adds the channel messages (§3, 0x63-0x67 and 0x6C, capability bit 9); MEM stays as it is for 1.0 clients. settings-proto (30 Nov 2026) adds the menu and its settings, the keys and the text queue (§3, 0x32-0x33, 0x52-0x53, 0x80-0x86, bits 10-12) and SPECTRUM's scale byte.

## 1. The frame
| offset | bytes | field |
|---|---|---|
| 0 | 2 | sync `C3 5A` |
| 2 | 2 | payload length, 0 to 1024 |
| 4 | 1 | message type (§3) |
| 5 | 1 | sequence: a request's own number, echoed in its reply; pushes count up on their own |
| 6 | length | payload |
| 6 + length | 2 | CRC-16/CCITT-FALSE (polynomial 0x1021, start 0xFFFF, no reflection, no final XOR) over bytes 2 to 5 + length |

- Every number is little-endian; text is UTF-8. A frame is 8 to 1032 bytes. The CRC is the one the stock CAT uses ("123456789" gives 0x29B1), sent low byte first.
- Why `C3 5A`: the USB receive path sorts packets by their first two bytes, A5 A5 to the stock CAT and `--` to the stock's text path, the rest to UHSDR's FT-817 driver (`docs/reports/usb-glue.md`). 0xC3 is not A5, not ASCII (no text command starts with it), not a BCD byte (no FT-817 command whose first parameter is a frequency starts with it) and not FE (Icom CI-V). 0x5A is 0xA5 with every bit flipped. To check in the glue job: no FT-817 command UHSDR reads takes 0xC3 as its first parameter.
- The decoder takes one byte at a time. It drops bytes until `C3 5A`, refuses a length over 1024 at once, and checks the CRC when the frame is whole. After any refusal it drops the first byte and looks for the next `C3` in what it holds, so a good frame behind garbage is still found. A partial frame idle for 500 ms is dropped, as the stock CAT parser does. Bytes that never make a frame get no reply: noise must not make traffic.

### Sharing a port with the stock CAT (rules for the glue job)
- USB: a packet goes to `firmware/oproto` when its decoder is in a frame or the packet starts `C3 5A` (`oproto_link_wants`); every other packet goes where it goes today. A host program doesn't mix stock CAT and our frames on one port.
- Byte streams (RS-232, Bluetooth): whichever parser is inside a frame keeps the bytes; when both are idle, `C3` starts ours and `A5` the stock's.

## 2. Session: version, capabilities, access
1. The client sends HELLO with its version, the longest payload it takes (at least 64) and a name up to 32 bytes ("web app, Chrome"). The radio answers HELLO_ACK: its version, its longest payload, model id and board variant (as the radio's tables use them), the capability bits and the client's access. Until a HELLO of the same major version, the radio takes only HELLO, PING and BYE, and answers anything else with ERROR "hello first". A session with no frame from the client for 5 s is closed, as a port closing is: an idle client sends PING at least every 2 s (the web app does).
2. Capability bits (u32): 0 state, 1 meters, 2 PTT, 3 spectrum, 4 decoder text, 5 text to send, 6 memories, 7 log, 8 audio (LAN only), 9 channels (1.1), 10 settings (MENU_READ, SET_GET, SET_STEP, SET_VALUE and SETTING pushes, 1.1), 11 keys (KEY, 1.1), 12 the text queue (TEXT_STATE and TEXT_SEND's clear flag, 1.1). A client uses only what the bits list.
3. Every client starts listen-only: it reads state and takes streams, and changes nothing. Messages marked "control" in §3 need control: the client sends CONTROL (want 1), the radio shows "Allow <name> on <link> to control and transmit?" and the operator answers on the radio. ACCESS tells the client each change. One client holds control at a time; another asking is told ERROR "busy". Control ends when the client gives it back (CONTROL 0 or BYE), when the operator takes it back on the radio, or when its link drops (USB port closed, Bluetooth gone, WebSocket closed). A new connection asks again. A HELLO on a link that holds control or is waiting resets it to listen-only (ACCESS reason 5), so a reloaded page starts over. After the operator refuses, or the prompt times out, the same link's CONTROL gets ACCESS listen-only, reason 2, at once for 10 s, with no prompt: a client can't raise the prompt again and again.
4. Why accept on the radio and not a pairing code: the person at the radio says yes at the moment it matters and sees who is asking and over which link, as TCI's listen-only clients and its ask-before-transmit work. There is no secret to show, type, keep or leak, and nothing is written to flash per client. The cost: someone must be at the radio once per connection, which remote operation (roadmap 55) will need an answer for (question for the owner).

## 3. Messages
C = client, R = radio. Payloads list fields in order; `name[n]` is n bytes after its count, `rest` the remainder of the payload. A payload shorter than its fields gets ERROR "bad length"; bytes past the known fields are ignored (§7).

| type | name | from | payload | control |
|---|---|---|---|---|
| 0x01 | HELLO | C | u8 major, u8 minor, u16 max payload, u8 n, name[n] (n up to 32) | |
| 0x02 | HELLO_ACK | R | u8 major, u8 minor, u16 max payload, u8 model, u8 variant, u32 capabilities, u8 access | |
| 0x03 | BYE | C | empty: gives back control, drops the link's PTT, stops its streams; a new HELLO starts over | |
| 0x04 | PING | C, R | u32 token | |
| 0x05 | PONG | C, R | u32 token, echoed | |
| 0x06 | ERROR | R, C | u8 code, u8 type it answers, u8 sequence it answers, u8 detail | |
| 0x10 | CONTROL | C | u8 want: 1 ask for control, 0 give it back | |
| 0x11 | ACCESS | R | u8 access (0 listen-only, 1 waiting for the operator, 2 control), u8 reason | |
| 0x20 | STATE_GET | C | empty; answered by STATE | |
| 0x21 | STATE | R | u32 RX Hz, u32 TX Hz, u8 mode, u8 flags, u16 filter width Hz, u16 power in 0.1 W | |
| 0x22 | STATE_SET | C | u8 mask, then for each bit set, in order: 0 u32 RX Hz, 1 u32 TX Hz, 2 u8 mode, 3 u16 filter Hz, 4 u16 power; answered by STATE as set (clamped) | yes |
| 0x23 | METERS | R | s16 signal in 0.1 dBm, u16 forward power in 0.1 W, u16 SWR x 100 (0 = none), u16 battery mV, s16 PA temperature in 0.1 degC | |
| 0x24 | SUBSCRIBE | C | u8 stream, u8 rate per second (0 stops it), u16 points (spectrum, else 0) | |
| 0x25 | SUBSCRIBED | R | the same, as the radio will send it (§4, §5) | |
| 0x30 | PTT | C | u8 on; repeated while on (§6) | on: yes |
| 0x31 | PTT_STATE | R | u8 on, u8 reason, u8 the TX check's own reason (0 = none) | |
| 0x32 | KEY | C | u8 key, u8 action (0 press, 1 hold, 2 release, 3 turn), s8 steps (turn: encoder steps, + clockwise; else 0); answered by KEY_DONE (1.1) | yes |
| 0x33 | KEY_DONE | R | u8 key, u8 action, as done (1.1) | |
| 0x40 | SPECTRUM | R | u16 frame number, u32 centre Hz, u32 span Hz, s16 level of point value 0 in 0.1 dBm, u8 dB per step x 10, u16 n, points[n] (u8, low to high frequency), then u8 scale (1.1, sent only when not 0): bit 0 the level and steps are calibrated dBm; absent or 0, dB relative to full scale (what the radio sends today) | |
| 0x50 | TEXT | R | u8 source, u8 flags (bit 0: end of line), rest: text | |
| 0x51 | TEXT_SEND | C | u8 target (1 CW keyer, 2 RTTY, 3 PSK), u8 flags (bit 0: send now; bit 1, 1.1: clear the queue first, and with no text cancel the send within one keyer tick), rest: text; a 1.1 radio answers TEXT_STATE | yes |
| 0x52 | TEXT_STATE | R | u8 target, u8 speed (WPM for CW, else 0), u16 queued (characters not yet sent), u16 room (characters the queue still takes); pushed when the queue empties and at most twice a second while it holds text (1.1) | |
| 0x53 | TEXT_STATE_GET | C | u8 target (1 to 3); answered by TEXT_STATE (1.1) | |
| 0x60 | MEM_GET | C | u16 index; answered by MEM | |
| 0x61 | MEM | R | u16 index, u8 flags (bit 0 in use, bit 1 skip in scans), u32 RX Hz, u32 TX Hz, u8 mode, u16 tone in 0.1 Hz (0 none), u8 n, name[n] (n up to 16) | |
| 0x62 | MEM_SET | C | as MEM; answered by MEM as stored | yes |
| 0x63 | CHAN_INFO_GET | C | empty; answered by CHAN_INFO (1.1) | |
| 0x64 | CHAN_INFO | R | u16 channel count, u8 name length, u8 raw length, u32 fields (bit n: the model keeps tag n; bit 31: raw), tones[7] (bit i: tone table entry i), dcs[13] (bit i: DCS table entry i), u8 n (up to 4), n x (u32 low Hz, u32 high Hz), u8 p (up to 8), p x u16 power level in 0.1 W | |
| 0x65 | CHAN_READ | C | u16 first, u16 count (at least 1); answered by a CHAN for each channel from first up to the last one, then CHAN_END | |
| 0x66 | CHAN | R | u16 index, rest: tags | |
| 0x67 | CHAN_END | R | u16 next index (the channel count when all were read) | |
| 0x6C | CHAN_SET | C | as CHAN; answered by CHAN as stored | yes |
| 0x68 | LOG_GET | C | u32 first record, u16 count; answered by LOG_REC frames, then LOG_END | |
| 0x69 | LOG_REC | R | u32 record number, rest: the QSO as ADIF fields | |
| 0x6A | LOG_END | R | u32 next record number (the count when all were read) | |
| 0x6B | LOG_ADD | C | rest: one QSO as ADIF fields; answered by LOG_END | yes |
| 0x70 | AUDIO | R, C | u16 counter, u8 format (1: 48 kHz 16-bit mono), rest: samples, 480 (10 ms) a frame | from C: yes, keyed |
| 0x80 | MENU_READ | C | u16 first, u16 count (at least 1); answered by a MENU_ITEM for each item from first, in menu order, then MENU_END (1.1) | |
| 0x81 | MENU_ITEM | R | u16 item id, u16 parent (the group's id, 0 the top), u8 kind, u8 flags, u8 n, label[n] (n up to 32) (1.1) | |
| 0x82 | MENU_END | R | u16 next item (the item count when all were read) (1.1) | |
| 0x83 | SET_GET | C | u16 item id; answered by SETTING (1.1) | |
| 0x84 | SETTING | R | u16 item id, u8 flags, s32 value, s32 min, s32 max, u8 n, text[n] (n up to 32: the value as the radio's menu shows it); also pushed when a setting changes on the radio (1.1) | |
| 0x85 | SET_STEP | C | u16 item id, s8 steps (not 0: + up, - down, as the encoder steps it in the menu); answered by SETTING as stored (1.1) | yes |
| 0x86 | SET_VALUE | C | u16 item id, s32 value (kinds number and on/off, and list as its index); answered by SETTING as stored (1.1) | yes |
| 0x90 | FT8_LIST | R | u16 slot (the slot's number in the UTC day), u8 mode (1 FT8, 2 FT4), u8 flags (0x01: the slot's last part), u8 n, then n lines to the payload's end: s8 SNR dB, s16 dt in 10 ms, u16 audio Hz, u8 kind, u8 m, text[m] (m up to 35). Pushed after each slot's decode, in parts, to links that sent FT8_CTL or read the settings (FT8 cap) | |
| 0x91 | FT8_CTL | C | u8 mode (0 off, 1 FT8, 2 FT4); answered by FT8_STATE (FT8 cap) | yes |
| 0x92 | FT8_STATE | R | u8 mode, u8 clock (0 the radio's own count, 1 its RTC, 2 set by a link), u32 UTC ms of the day as the radio reckons it, u32 the longest decode slice since FT8 or FT4 was turned on, in CPU cycles (480 a microsecond; 0 until measured; absent from a radio before `ft8-fixes`) (FT8 cap) | |
| 0x93 | FT8_CLOCK | C | u32 UTC ms of the day (below 86400000), for the slot clock; answered by FT8_STATE (FT8 cap) | yes |
| 0x94 | DECODE | R | proposed, not in 1.1 (the decoders' glue job adds it): u8 decoder (1 NavTex, 2 DSC, 3 Feld Hell), u8 kind, rest by kind: 0 text, the characters as decoded (NavTex, '*' for a lost one); 1 NavTex message start, B1, B2, s8 number (-1 lost); 2 NavTex message end, u8 complete, u16 characters, u16 lost; 3 a DSC call as one line of text (`dsc_call_text`) then the call's fields as sent; 4 Hell columns, u32 first column, then 14 bytes (0-255, bottom first) a column. Sent while that decoder runs ([decoders-host](reports/decoders-host.md)) | |

- Modes: 0 LSB, 1 USB, 2 CW, 3 CW reverse, 4 AM, 5 FM, 6 digital LSB, 7 digital USB. STATE flags: 0 transmitting, 1 split, 2 VFO B, 3 TX lock on, 4 TX range Regional (the old region lock), 5 squelch open. Streams: 1 state (a STATE on each change), 2 meters, 3 spectrum, 4 decoder text, 5 audio. TEXT sources: 1 CW, 2 RTTY, 3 PSK, 4 FT8, 5 FT4, 6 APRS, 7 the radio's own notices.
- Channel tags (1.1): u8 tag, u8 length, value, in tag order. 0x01 u32 RX Hz (0: the channel is empty), 0x02 u32 TX Hz, 0x03 u8 mode (the eight modes, then 8 wide FM, 9 DMR, 10 packet), 0x04 and 0x05 u16 RX and TX tone in 0.1 Hz (0 none), 0x06 and 0x07 u16 RX and TX DCS (the code's octal value in bits 0-8, bit 15 inverted, 0 none), 0x08 name (printable ASCII, up to the model's name length, at most 32), 0x09 u8 power (an index into CHAN_INFO's levels), 0x0A u32 step Hz, 0x0B s32 offset Hz (TX minus RX), 0x0C u8 flags (bit 0 skip in scans, bit 1 TX off), 0x10 u32 DMR own id, 0x11 u32 DMR call id, 0x12 u8 DMR call type (0 group, 1 private, 2 all), 0x13 u8 colour code (0-15), 0x14 u8 slot (1 or 2), 0x7F raw: the model's record with the bytes the named tags carry zeroed, so a backup restored to the same model gives back the same record. Tables: tone entry i is UHSDR's 55 tones (the 50 standard ones and 150.0, 213.8, 221.3, 237.1, 245.5 Hz), DCS entry i the 104 standard codes (`oproto_tones`, `oproto_dcs`).
- A radio sends only the tags CHAN_INFO lists, an empty channel as its index and RX 0, and leaves raw out when the frame would pass the client's max payload. A client keeps the tags it doesn't know and sends them back as they came. A model that differs (TBR-119, Q900) lists its own tags and limits.
- CHAN_SET: tags not sent keep their stored values; raw goes first and the named tags over it; RX 0 clears the channel. A tag the model doesn't list is ignored, and the answer shows what was stored. Offset without TX sets TX to RX plus the offset; both sent must agree. A value outside the model's limits (frequency ranges, tone and DCS tables, power levels, name or raw length) refuses the whole set with ERROR 3 and nothing is written. A fixed tag of the wrong length or a tag past the end is ERROR 2; a tag twice is ERROR 3.
- Menu and settings (1.1). Item ids are the radio's own, fixed for a firmware build; the client reads the tree with MENU_READ rather than keeping a list, so a new setting or another model (TBR-119, Q900) needs no app change. Kinds: 0 group, 1 list (named values, stepped), 2 number (value in min to max), 3 on/off, 4 info (read only), 5 action (a step up runs it). MENU_ITEM flags: bit 0 the menu shows it now (it applies to this mode, band or model), bit 1 TX-related, bit 2 takes effect after a restart. SETTING flags: bit 0 value, min and max hold (number, on/off and list kinds; else they are 0 and only the text counts), bit 1 pushed because it changed on the radio (the menu, a key, the stock CAT).
- A step or a value goes through the same code as the radio's menu, so its checks, limits and side effects match: a step past the end stops there, as the encoder does. SET_VALUE outside min to max, or on a kind that takes none, a step on a group or info item, or an id the radio doesn't have, gets ERROR 3 and changes nothing. A TX-related setting changed while TX is on or asked for gets ERROR 7 (busy). The filter and PA bound is not a menu item and nothing here reaches it; TX lock, TX range (Filters, the default; Regional; Wide open) and the region are TX-related items like the rest. A SET_STEP or SET_VALUE runs over the main loop's passes, at most 250 steps a pass in RX and 16 during TX, and the SETTING reply comes when it is done; if the port loses control first (the operator takes it back), the rest is dropped and the answer is ERROR 4.
- Keys (1.1). Ids, by the key map's names (`firmware/keys/keys_map.c`): 0x00-0x09 the digits 0 to 9, 0x10 MODE, 0x11 BAND, 0x12 RF, 0x13 BW, 0x14 AF, 0x15 PA, 0x16 MENU, 0x17 UP, 0x18 DOWN, 0x19 LEFT, 0x1A RIGHT, 0x20 the tuning encoder (turn only). Press is a short press; hold puts the key down until its release, so the radio's own long press and repeat apply; the radio releases a held key when control ends, the link drops, or 5 s pass with no release. A key goes into the same queue the front panel fills, so it does what the key does there and nothing more; the PTT key is not one of them (PTT is the PTT message, §6). A key the model doesn't have, or a turn on a key, gets ERROR 3. A link's LEFT is a key like the others and doesn't take control back (§6.6 is the radio's own LEFT).
- Backup (the web app's file, beside the channels): `settings`, a list of item id, label and value (and text) for each number, on/off and list item; restore shows what will change first and sets each with SET_VALUE, and skips TX-related ones unless asked.
- ERROR codes: 1 unknown type, 2 bad length, 3 bad value (a mask bit, mode or count it doesn't know), 4 listen-only, 5 hello first, 6 version, 7 busy, 8 not for this side (a radio message sent to the radio), 9 TX refused (detail: the TX check's reason), 10 not stored (MEM_SET or CHAN_SET: the radio could not save the channel, which stays as it was: the store is full, read only or closed, a flash write failed, or eight saves already wait for TX to end). Nobody answers an ERROR with an ERROR.
- ACCESS reasons: 0 none, 1 the operator accepted, 2 the operator refused, 3 another client has control, 4 the link dropped, 5 given back, 6 the operator took it back. PTT_STATE reasons: 0 as asked, 1 refused by the TX check, 2 listen-only, 3 the keep-alive lapsed, 4 another source is keying, 5 the link closed, 6 the operator unkeyed.

## 4. Spectrum and waterfall
- The client sets the rate (1 to 30 a second) and the point count (32 to 512) with SUBSCRIBE; SUBSCRIBED gives what the radio will send after the link's budget (§5). The waterfall is the client's history of SPECTRUM frames: no second stream.
- Reducing 512 points to n: point i is the largest of source points i x 512 / n up to (i + 1) x 512 / n, in whole numbers, so every source point is in exactly one output point and any n works, not only divisors of 512. The largest and not the mean, because a CW carrier or a weak FT8 signal fills one source point: the mean of four would show it 6 dB down at 128 points, and taking every fourth point would miss three in four of them. Noise reads a little high, which a display can live with; a lost signal can't be seen at all.
- Frame numbers count up by one per frame sent to that client; a gap means frames were skipped (§5).

## 5. Links: budget and flow control
| link | rate | what the protocol carries | the largest stream |
|---|---|---|---|
| Bluetooth SPP | the module's UART at 115200, 8N1: 11 520 B/s each way | control and streams; no audio | the radio keeps its streams under 8 000 B/s (70 %), leaving room for replies: 512 points up to 14 a second (535 B a frame), 256 up to 28 |
| USB full speed | 12 Mbit/s bulk, at most 1.2 MB/s (19 packets of 64 bytes a millisecond), beside UAC1 audio | control and streams; audio is the USB sound card | 512 points at 30 a second: 16 KB/s |
| LAN | 10 or 100 Mbit/s; the MCU's LwIP is the real limit | everything, audio included | audio 96 KB/s each way plus 16 KB/s of spectrum, under 250 KB/s with WebSocket headers |

- The radio never waits on a link. Replies (HELLO_ACK, STATE, ACCESS, PTT_STATE, ERROR and the rest) go first and are dropped only while the host isn't reading: on USB a full CDC buffer skips every send, PTT_STATE included, so a client that stops reading can miss that the radio unkeyed, never that it keyed. A stream frame goes out only when the whole frame fits in the link's free send space (the CDC transmit buffer, the UART's transmit ring, LwIP's send buffer); otherwise it is skipped, never cut or queued behind others, so the newest frame wins and a slow or stalled client costs the radio nothing. On USB, a program that stops reading fills the buffer and its streams stop until it reads again.
- A client that sees gaps in frame numbers asks for a lower rate or fewer points. It sends requests one at a time, waiting for each reply (or 1 s), and on Bluetooth keeps them under 2 000 B/s.

## 6. TX safety (no setting removes any of it)
1. A link's PTT keys through `RadioManagement_Request_TxOn`, as the FT-817 driver's CAT PTT does, so it meets the hardware bound, the TX protection check, TX lock and the TX range in `RadioManagement_SwitchTxRx` (`docs/reports/tx-protect.md`). No new TX path; a refusal comes back as PTT_STATE reason 1 with the check's reason.
2. Listen-only until the operator accepts on the radio (§2). PTT on from a listen-only client gets PTT_STATE off, reason 2.
3. Keep-alive: while keyed, the client repeats PTT on every 250 ms; the radio answers the first PTT on and each change, not the repeats. It unkeys 1000 ms after the last one (PTT_STATE reason 3), and at once when the link drops or the client sends BYE. Other messages don't count: the repeat says the client still means to transmit, not only that it is alive. Why 1000 ms: it rides out three lost repeats and the 100 to 200 ms stalls Bluetooth SPP and USB scheduling show, and it caps a carrier left on by a pulled cable, a crashed tab or a phone out of Bluetooth range at one second. A page hidden in a background tab has its timers slowed to once a second, so the web app sends the repeats from a worker.
4. Text queued to the CW keyer or a digital mode is keyed by the radio's own keyer through the same check, and the queue is cleared when the client's control ends.
5. The RTS hazard. Opening a serial port raises DTR and RTS on Linux and Windows unless the program changes them first, and Web Serial gives a page no way to open with RTS low. UHSDR's FT-817 loop keys on virtual RTS. The rule for the USB glue job:
   - RTS never keys at the moment the port opens. A line-state request that raises DTR is an opening, whatever RTS says; RTS keys only when it goes from low to high at least 500 ms after DTR rose, with DTR still high. Programs that key by RTS lower it after opening (Hamlib does, to check).
   - From the first HELLO on the USB port until DTR falls (the port closes), RTS keys nothing: our apps key only with PTT frames.
   - RTS or DTR falling unkeys at once, as now, and an RTS key-up goes through the same TX check, as now.
   - A host test of this line-state rule ships with the glue.
6. Who holds control and PTT (`firmware/opctl`, host-tested):
   - A HELLO starts a session listen-only: access, a key-up and the prompt never carry over from the last one. So does a close and reopen of the USB port, counted from the DTR changes as they arrive, even when both come between two passes of the main loop.
   - The prompt takes only a short press that began at least 300 ms after it was drawn; a long press, or one begun earlier, answers nothing. For 10 s after a refusal or the 60 s timeout, a CONTROL gets ACCESS listen-only, reason 2, at once, with no prompt.
   - The operator takes control back on the radio: the radio's PTT while a link holds TX, or LEFT at any time a link has control. The radio unkeys, sends ACCESS listen-only, reason 6 (and PTT_STATE off, reason 6, when keyed) and says so on the screen. Control comes back only through a new CONTROL and a new accept.
   - After a PTT_STATE off the client didn't ask for (reasons 1, 3 and 6 pushed by the radio), a PTT on gets PTT_STATE off with that reason and keys nothing until the client sends PTT off. A hung page's repeats can't key again.
   - The pre-check before a key-up asks the TX check about the TX frequency, the split VFO's in split. Another source keying, or a key-up of its own still pending, gets reason 4.
7. The frequency while keyed: STATE_SET with an RX or TX frequency while TX is on or asked for gets ERROR 7 (busy) and changes nothing. Whatever else moves the frequency in TX (the encoder, the stock CAT), the TX check is asked again, and a refusal leaves the frequency where it was and unkeys (PTT_STATE reason 1 with the check's reason). That holds for the dial too: after a refusal in TX the display, STATE and CAT show where TX is, and RX comes back there.
8. The Bluetooth mic's PTT (the module's own frames on its UART, `04 00 00` press and `04 00 01` release, not our protocol): the first press after each Bluetooth connection keys nothing and shows "Allow the Bluetooth mic to transmit?" on the radio, with the control prompt's rules (RIGHT allows, LEFT refuses, the 300 ms guard, a held key answers nothing, 60 s unanswered refuses, nothing asks again for 10 s after a refusal). Allowing keys nothing; the mic's next press keys, through the same TX check. It unkeys, and asks again next time, on the module's DISCONNECT line, a new CONNECT, line errors, and the 5 s silence close of a session of ours on the Bluetooth port; the TOT is the backstop. A key-up the TX check refuses, or a TX that ends on a protection trip, clears the mic's PTT. The receive-only image shows no prompt and never keys.

## 7. Versioning
- Major 1, minor 1 (1.1 added the channel, menu, settings, key and text queue messages and SPECTRUM's scale byte). A minor version only adds: new types, new capability bits, new fields at the end of a payload. A receiver reads the fields it knows and ignores the rest; a client ignores types it doesn't know, the radio answers them with ERROR 1. So an older client and a newer radio talk at the client's level with nothing special, and a newer client reads the radio's minor and capability bits before it uses anything newer. A payload that ends in `rest` can't gain fields: a new type replaces it.
- The major changes only when an existing field moves or changes meaning. The frame header and the first two bytes of HELLO and HELLO_ACK (major, minor) never change, so each side can read the other's version. When the majors differ, the radio answers HELLO with HELLO_ACK and ERROR 6, and takes nothing else; the client says which side to update.
