# Frequency hopping and encryption: the open design (roadmap 42 and 43)

Design only, no code (hop-crypt job, 3 Dec 2026). Every figure is marked: static reading (the stock's code, `docs/hardware-reference.md`), datasheet, estimate (arithmetic from stated inputs) or guess. Nothing here is measured on this radio yet.

## 1. The stock, briefly
- The FHSS app (HFSS in the manual) has Frequency Hopping on/off, Hop Count, Encryption on/off, Secret Key (a number), OWN ID and Target ID (1-255).
- Hopping: a hardware timer (TIM4) steps through the stored memory channels in order, Hop Count steps a second (1-1000); Hop Count is also how many channels the cycle holds. It steps only once a GPS-ready flag and a sync flag are set. Each rising edge on PB5 (likely the GPS pulse, a guess) restarts the cycle at channel 1, so radios align once a second. Nothing secret enters the order. While hopping, the tuning routine skips the Si5351 writes.
- Encryption, Secret Key, OWN ID and Target ID are stored and shown only: nothing on air reads them (`docs/reports/dmr-trace.md`, medium-low). The DMR module has no encryption either.

## 2. Encryption
### What can carry it
| mode | carries it | how | cost |
|---|---|---|---|
| FreeDV 1600, 700D | voice | the codec2 bits XORed with a keystream before the modem's FEC | no extra bits; the key-up header takes 80 ms (1600) or 160 ms (700D); late entry rides the modem's text bits |
| packet (AX.25 1200, KISS) | yes | info field sealed, addresses clear | 34 bytes on a one-frame message, 227 ms at 1200 baud |
| APRS-style | between our radios | sealed info field, printable (base91) under APRS's user-defined format `{` | 34 bytes, then +25 %: about 43 characters |
| JS8 free text | slowly | the whole message sealed, sent as data frames | about 3 more frames, 45 s at Normal (guess on JS8's frame size) |
| FT8, FT4 | no | 71 bits a slot leaves no room for a nonce and a tag | none |
| the apps' chat | yes | the app gives the radio the text; the radio seals it in the chosen data mode | that mode's |
| protocol to the apps | LAN | a sealed session (below); USB is a cable; Bluetooth has the module's pairing | 16 bytes a frame |
| analog FM, SSB, AM | no | no bits to encrypt; an inverting scrambler is not encryption, and we don't offer one as such | none |
| CW | later, text only | sealed text sent as five-letter groups by `cwtext` | about 28 letters, 17 s at 20 WPM |

### The cipher
| | ChaCha20-Poly1305 (RFC 8439) | AES-256 CTR and GCM (NIST SP 800-38D) |
|---|---|---|
| H743 hardware | none needed: adds, rotates, XORs | none: the H743 has no AES unit, the H753 does (datasheet) |
| M7 cost (estimate from published Cortex-M4 figures) | 10-20 cycles a byte with Poly1305, constant time in plain C | table AES about 35 a byte plus software GHASH 50-100; constant time needs bitsliced AES, about 100 |
| timing leaks | no tables, no secret-dependent loads | T-tables leak through the M7's data cache unless kept in DTCM |
| flash | 2-3 KiB | 4-10 KiB with tables |
| RAM | about 200 B of state | 240 B round keys, 256 B GHASH table, 4-8 KiB of tables in DTCM |
| a repeated nonce | leaks the two plaintexts' XOR, that nonce's tag can be forged | the same, and GHASH's key leaks: every tag under the key can be forged |
| browser | not in WebCrypto's standard set (a draft adds it; guess on dates): a small library, noble-ciphers (MIT) | native AES-GCM and AES-CTR in every current browser |
| radio library | Monocypher (CC0 or BSD-2-Clause, audited 2017) | Mbed TLS (Apache-2.0) |

Both licences fit a GPLv3 fork and the web app. **Pick: ChaCha20-Poly1305.** The radio does nearly all the work (every frame on air), it has no AES unit, and ChaCha20 is constant time in plain C with a third of the code. One function gives voice its keystream (ChaCha20 alone) and data its sealing (with Poly1305). The browser needs the cipher only for the LAN session; a library runs it far above the link's 250 KB/s. A GCM nonce slip costs more than a ChaCha one.

### The key
- Master key = PBKDF2-HMAC-SHA-512 (RFC 8018) of a passphrase, salt `pmr171-hc1/` plus the net name (the group's name, 0-12 characters), 200 000 iterations, 32 bytes. Estimate 3-6 s on the radio was likely low: 1.1 s on the host in job 1 suggests 8-20 s (a guess), less a third with HMAC's inner and outer states computed once; measured on the radio in job 2; the count may change until the first key exists, then the scheme version fixes it. The apps do the same through WebCrypto (PBKDF2 and HKDF over SHA-512 are standard there).
- Sub-keys by HKDF-SHA-512 (RFC 5869), one per use: `voice`, `data`, `link`, `hop`, `rendezvous`, `id`; salt empty (64 zero bytes), info the bare label in ASCII, 32 bytes each (chosen in job 1; the web app must match).
- Key id: the first 2 bytes of the `id` output, shown as 4 hex digits (`3F2A`). Operators compare it to know they hold the same key; it goes clear in each header so a receiver picks its slot. Two keys share an id once in 65 536: data then fails its tag, voice plays noise.
- Four slots, each a net name, a key id and the 32-byte master. The passphrase is never stored.
- On the radio: Keys, a slot, the passphrase by T9 (`firmware/t9`; its word list makes five random words quick), the net name; the radio derives and shows the key id. From the apps: the app derives the master and sends it in KEY_SET over USB, paired Bluetooth or a sealed LAN session, never an open LAN link. The radio never sends a key back.
- Kept in the combined store, flash sectors 12-13 (CHS2, `docs/flash-design.md` §3), as a record of its own; builds before it kept them in the config store, sectors 10-11. Never the serial EEPROM, never sectors 0, 14 or 15. The backup the restore tools write holds no keys, so a restore clears them.

### Nonces
- The 96-bit nonce is a 64-bit session from the H743's true random number generator (datasheet; it has seed and clock fault flags) plus a 32-bit counter.
- A new session at each key-up (voice) and each message (data). Nothing is stored, so a power-off, a restored backup or a failed flash write can't bring back an old nonce. Under one key, two sessions match by chance about once in 2^32 (birthday bound). An RNG fault refuses sealed TX, with a message.
- Voice's counter is the codec frame number since key-up, checked by each late-entry block. A data message's counter starts at 0 (its chunk number when it spans frames).
- Replays: a receiver keeps the last 64 sessions per key and drops a repeat; data frames also carry their send time (Formats). The list is in memory only, so it is empty after a restart, and 64 later messages push an entry out: from then on only the send time stops a repeat, and only when both radios had a trusted time. With both, a frame up to 10 minutes old is still taken after a restart; without, one of any age is. A repeat can't be changed or read by whoever sends it. The RNG check refuses a session equal to any of the last 8.
- Voice is sealed but has no tag: 128 bits each 40 ms would be 3200 bit/s, more than the codec. Bits can be flipped (garbled audio); the speech can't be read. Data, text and the LAN session carry a tag on every frame; a frame that fails is dropped and counted.

### Formats
- Voice header at key-up: session 64 bits, key id 16, OWN ID 8 and Target ID 8 (XORed with keystream block 2^32-1, kept for this), CRC 8: 104 bits, two codec frames in 1600 (2 x 52), one modem frame in 700D (4 x 28 = 112, with a 16-bit CRC). The receiver repeats the last codec frame over it.
- Late entry: the header plus the counter's low 16 bits, in the modem's text bits (700D: 4 per 160 ms frame, 25 bit/s, from the fork's `ofdm.c`; 1600: 25 bit/s, a guess to check), so every 5 s or so, no speech lost. FreeDV's clear callsign text takes turns with it.
- Glue: today's `freedv_comptx` (speech in, modem out) splits into codec2 encode, XOR, `freedv_codectx`; receive is `freedv_codecrx`, XOR, codec2 decode. Both calls are in the fork's FreeDV API. A bit error stays one bit error.
- Sync lost mid-over: the receiver counts 40 ms a frame through the gap and confirms at the next late-entry block; a wrong count plays noise up to 5 s (guess).
- Data frame, version 2: version and slot 1 byte, key id 2, session 8, ciphertext, tag 16: 27 bytes more. The tag covers the first 11 bytes and, on AX.25, the address fields and the control and PID bytes, so a frame moved to other addresses or another frame type fails (source and destination; digipeaters rewrite the path, so it stays out). The sealed plaintext starts with OWN ID, Target ID (0 everyone), the message's chunk count and the send time (u32 minutes since the hop epoch, 0 when the sender's clock isn't valid), 7 bytes, then the payload: 34 bytes in all on a one-frame message. A receiver whose clock is valid (GPS, the app, or a burst from a radio timed by them) drops a frame sent more than 10 minutes before its clock (`CRYPTDATA_OLD_MIN`) or more than 2 minutes after it (`CRYPTDATA_AHEAD_MIN`, room for the sender's clock error); without one, only the 64-session window applies, as it does to a frame whose send time is 0. Version 1 frames aren't taken as sealed. A message of up to 16 chunks shares one session; the chunk number is the counter, which the receiver finds by trying 0-15 until the tag holds (`firmware/cryptdata`).
- LAN session: HELLO and HELLO_ACK each add 16 random bytes; a key per direction = HKDF(`link` key, both); every payload sealed, nonce = direction bit and a 64-bit frame count. 16 bytes a frame, 1.6 % on 1 KB audio frames, about 1 % of the CPU at 250 KB/s (estimate).

### The stock's settings on ours
- Encryption on/off: Crypt off/on, default off.
- Secret Key (a number): not carried over. It never reached the air, and a number is a weak key; ours comes from a passphrase.
- OWN ID 1-255: the same, sealed in each header, shown by the receiver.
- Target ID 1-255: 0-255, 0 for everyone (the default). A receiver plays an over or shows a message for its OWN ID or 0 and counts the rest.

## 3. Hopping
### What hops
- Analog FM, SSB, AM and CW: yes; each hop mutes both ends for its dead time.
- Packet and APRS-style: per frame; a frame stays on one channel and waits for a dwell edge.
- FreeDV 700D: only if the gap test passes (section 4, test 9): the receiver fills each hop's dead time with zeros so the modem keeps its timing, and the LDPC code may cover the few ms lost from one OFDM symbol (guess). FreeDV 1600: hops only between overs until that test says otherwise.
- FT8, FT4, JS8, WSPR: no; their decoders expect one 12-15 s transmission on one frequency.

### The pattern
- Hop key = HKDF(master, `hop`). For cycle c, the ChaCha20 keystream (hop key, nonce c) drives an unbiased Fisher-Yates shuffle (rejection sampling) of the set's N channels: each channel once per cycle, a new order every cycle. Slot s uses entry s mod N of cycle s div N. 2 KiB for N up to 1024; a shuffle takes about 0.15 ms (estimate).
- Slot s = whole dwells since 2026-01-01 00:00 UTC on the time base below.

### The time base
- GPS (when fitted; not confirmed on this unit): NMEA gives the second, the pulse on PB5 its edge (PB5 as the GPS pulse is a guess from the stock). Rates divide a second exactly (1, 2, 4, 5, 8, 10, 20, 25, 40, 50 a second), so slot edges fall on the pulse.
- The apps' time: TIME_SET with the app's UTC when it sends and its last PING round trip; the radio takes the UTC plus half the round trip, the message's age when it lands; with half the round trip above the guard at the current rate it sets the clock but doesn't count as synced, and parks; a phone's clock is within 10-100 ms (guess). Enough for dwells of 250 ms and more without bursts.
- None needed: the transmitting radio's clock rules its over. At key-up it sends a sync burst on the rendezvous channel (the `rendezvous` key picks one channel of the set): a 1200 baud AFSK frame with its slot number, key id and a 64-bit tag, about 250 ms (estimate). A transmitter with no fix keys on its own clock (the RTC if set, else the last clock it had, else the hop epoch plus its run time; HOP_STATE time source 4). The burst carries the slot, key id, rate, the sender's time source and a 64-bit tag: 39 bytes, 388 ms typical, 442 ms at most (worst bit stuffing). Repeats go at the sender's slots with s mod (5 x rate) = 0 (every 5 s), the first at least a burst's span after the key-up one. Both ends sit on the rendezvous channel for every dwell a burst spans, ceil(442 ms / dwell): 5 dwells at 10 a second, 23 at 50, 1 at 1, so the over pauses there (10 %, 9 % and 20 % of the time). A burst whose tag passes, heard during an over, outranks GPS and app time for that over; after it the receiver goes back to its own best source. A receiver at another rate ignores it. Two radios with no GPS and no app work; GPS shortens joining and holds alignment through fades.
- Old bursts: a burst from a GPS- or app-timed sender is refused, in every state, when its slot isn't after the last such one taken, or its slot edge is more than 2 s plus 50 ppm of the time since the receiver's last GPS or app fix behind the receiver's clock (`HS_OLD_BASE_US`, `HS_OLD_PPM`). An own-clock or burst-timed sender's burst is taken unless older than the last of the same over: it rules its over. The risk left: a recorded burst from such a sender, replayed after its over, moves a listener to the old slot until two scheduled bursts are missed plus Hop hold; it needs a recording made under the net's key, not a forgery.
- Drift between overs: a crystal at 20 ppm (guess) is 1.2 ms a minute, inside the guard at 10 hops a second; each burst resets it.
- Lost sync: after two scheduled bursts are missed the receiver hops on its own clock for Hop hold (default 30 s), then parks on the rendezvous channel, shows "no sync" and waits for a burst. A burst whose tag fails is ignored.

### The dwell this hardware can reach
| step | per hop | basis |
|---|---|---|
| SPI4 PLL (the receive LO): 3-byte words 10 us apart | about 0.1 ms for six words | static reading; the word count a guess |
| SPI4 PLL lock (chip not identified; the stock checks none) | 0.05-1 ms | guess |
| BK4819 retune in TX (HF: dial + TX IF; FM above 17 MHz: the dial) | writes tens of us, lock 0.5-5 ms | guess |
| Si5351: CLK2 stays at 4 x the TX IF within a mode | none | static reading |
| expander 7 band-pass and expander 4 band code, soft I2C | 0.2-0.5 ms each, skipped when unchanged | estimate: about 36 bits at 100 kHz |
| low-pass relays below 108 MHz: four latching coils, 10-11 ms each | 40-44 ms | static reading, two anchors |
| receive filters and DSP settling | 2-5 ms | guess |
| TX ramp down and up around a hop | 2-4 ms | guess (a setting) |

- So a hop set stays inside one hop cell: one low-pass setting (edges 2.7, 4.6, 8, 15, 22, 30, 70, 108 MHz), one expander-4 range (12, 30, 60, 108, 240, 960 MHz), one band-pass pattern, one side of 64 MHz (where the receive IF changes) and of 17 MHz for FM TX. A hop then costs about 1-6 ms in receive and 3-10 ms in transmit (estimate from the guesses above).
- Dead time under 10 %: dwells of 20-60 ms in receive and 30-100 ms in transmit, so 10-50 hops a second. Ours: 1-50, default 10 (the stock's default). The stock's 1000 a second (1 ms) is shorter than one hop's dead time here.
- To measure (receive only first): the DWT cycle counter around each step, and a steady carrier to see the PLL settle.

### Channel set and the TX range
- Range: start, end and step (1-1000 kHz), N up to 1024. Or Memories: a first and last memory (1-1000), the stock's way.
- Checked when set: every channel inside one hop cell and inside the TX range setting (regional, filters, wide open). Checked again at every hop in transmit by the same TX check as the dial; a hop that fails sends nothing for that dwell and is counted. The SWR trip and every other protection hold; an SWR trip ends the over.

### The stock's Hop Count
- Hop Count goes to Hop rate (clamped to 50) and, under the Stock order pattern, to the memory set 1 to Hop Count.
- Stock order: memories 1 to N in order, restarting at each GPS pulse, no key: for hopping with stock radios, if they hop on air at all (not confirmed). Built 30 Dec 2026, receive only; the rows say "stored channels" and "in order".

## 4. Settings, screens, protocol and tests
| setting | range | default |
|---|---|---|
| Crypt | off, on | off |
| Crypt key | slot 1-4 | 1 |
| Crypt receive | clear and sealed, sealed only | clear and sealed |
| OWN ID / Target ID | 1-255 / 0-255 (0 everyone) | 1 / 0 |
| Keys 1-4 | net name, passphrase (T9) or from the app; shows the id; clear | empty |
| LAN seal | off, on | off |
| Hop | off, on | off |
| Hop set | range, memories | range |
| Hop start, end, step | one hop cell; step 1-1000 kHz | the dial to 19 steps above; 25 kHz |
| Hop memories | first, last (1-1000) | 1, 10 |
| Hop rate | 1, 2, 4, 5, 8, 10, 20, 25, 40, 50 a second | 10 |
| Hop pattern | keyed, stock order | keyed |
| Hop time | auto (GPS, then the app, then bursts), GPS only, bursts only | auto |
| Hop hold | 5-300 s | 30 s |

- Screens: in the status bar a lock with the key id when Crypt is on, a hop mark with the rate and time source (G, A, B or -), "no sync" in amber. On receive: "sealed 3F2A, OWN 12", "sealed, key 3F2A not held" (muted) or a failed-tag count. Keys: four slots with names and ids; entry by T9, net name, a progress bar while deriving, the id to confirm. Hop: the set, N, the cell's edges, rate, pattern, time source, sync, refused hops.
- Protocol 1.3 (additive), capability bits crypt, hop and sealed link: KEY_LIST (per slot: present, net name, id); KEY_SET (control: slot, net name, 32-byte master; refused on an open LAN link); KEY_CLEAR (control: a slot or all); CRYPT_STATE push (on, slot, id, last receive: clear, sealed with id and OWN ID, unknown id, failed tags); HOP_STATE push (on, rate, N, time source, synced, slot, refused hops); TIME_SET (control: UTC ms u64, round trip ms); HELLO and HELLO_ACK carry 16 random bytes when the sealed bit is asked. The rows above go through SET_GET, SET_STEP and SET_VALUE.

Host tests:
1. Crypto: RFC 8439's ChaCha20, Poly1305 and AEAD vectors; SHA-512 (FIPS 180-4 examples); HMAC-SHA-512 (RFC 4231); PBKDF2 and HKDF over SHA-512 against Python's `hashlib` and Node's WebCrypto, from one vector file the C and web tests share.
2. Keys: one passphrase and net name give the same master and id on the radio code and in the web app; one character changed gives another id; the store round trip; clearing.
3. Nonces: a new session each key-up and message (RNG stubbed); an RNG fault refuses sealed TX; a replayed session is dropped.
4. Voice: codec bits through the keystream, `freedv_codectx`, a channel with bit errors, `freedv_codecrx` and back: the same bit error rate as without the cipher; joining 10 s into an over decodes within one late-entry block; a wrong key mutes; the Target ID filter.
5. Data: a round trip per mode; one flipped bit or a moved address fails the tag.
6. Pattern: two instances with one key agree over a million slots; each channel once per cycle; another key differs; channel use passes a chi-square test.
7. Cells and TX: a set across a filter edge is refused; a stubbed TX check failing one channel sends nothing for that dwell; an SWR trip ends the over.
8. Time: a pulse with jitter, clocks drifting 50 ppm, bursts and late joining, the hold, then parking; a burst with a bad tag ignored.
9. FreeDV gap: 700D with a few ms of zeros every dwell, the bit error rate against dwell, which sets FreeDV's shortest dwell.
10. Stock order: memories 1 to N, restarting at each pulse.

## 5. Jobs to build it
Flash about 15-25 KiB and RAM under 8 KiB in all (estimate), of 585 KiB and 375 KiB free.
1. crypt-core: SHA-512, HMAC, PBKDF2, HKDF, ChaCha20, Poly1305 and the AEAD (Monocypher in `firmware/third_party`), test 1. Small. Nothing from the device or the owner.
2. crypt-keys: slots in the config store, the RNG with its fault flags, the keys screen, KEY_* messages, the web app's key entry, tests 2-3. Medium. Device: a flash of our image (owner's OK) to time PBKDF2 and check the RNG; no TX.
3. hop-core: the pattern, hop cells from the filter tables, the channel set, the TX check per hop, HOP_STATE, the settings, tests 6-7. Medium. Nothing from the device.
4. crypt-data: sealed packet, APRS-style and chat, the replay window, CRYPT_STATE, test 5. Medium. On air: two of our radios, or one into a dummy load and a receiver feeding the host decoder; each key-up with the owner there.
5. crypt-voice: the FreeDV glue split, header and late entry, test 4. Medium-large. On air as in 4.
6. hop-rf: a fast retune that writes only what changes, the TX ramp, the hop timer. Medium. Device: receive-only timing first (DWT), then TX hops into a dummy load with the owner there.
7. hop-sync: TIME_SET, bursts, the hold and parking, the GPS pulse, tests 8 and 10. Medium. Device: a GPS module for GPS sync, and PB5 confirmed as its pulse (scope or SWD).
8. freedv-hop: test 9, then FreeDV hopping if it passes. Small. Host only.
9. crypt-link: the sealed LAN session, after the LAN link (roadmap 46 and 75). Small-medium.
10. Later: sealed JS8 (after JS8 send), CW letter groups, Stock order (only with a stock radio to test against).
