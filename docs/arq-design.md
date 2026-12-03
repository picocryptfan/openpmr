# Data with our own ARQ: the design (roadmap 61)

Design only, no code (arq-design job, 3 Dec 2026). What it's for: chat, files and mail between our radios with no other software, from the web app on USB, Bluetooth or the LAN, chat from the radio alone, and mail to the internet through a station that gates it (coverage rows FreeDATA, file and email transfer over HF, Winlink). Every figure is marked: published (codec2's data-mode table in its `README_data.md`, quoted from memory because this job had no network: the first job checks each one against the pinned release), static reading (this repository or the fork), estimate (arithmetic from stated inputs) or guess. Nothing here is measured on this radio yet.

## 1. The modems

| waveform | net bit/s | payload a frame | frame | bandwidth | floor, dB in 3 kHz | use here |
|---|---|---|---|---|---|---|
| codec2 DATAC0 | 291 | 14 B | 0.44 s (burst 0.66 s) | 500 Hz | MPP 0 (70 %) | signalling at step 2 |
| codec2 DATAC13 | 64 | 14 B | 2.0 s (burst 2.20 s) | 200 Hz | MPP -4 (90 %) | signalling at steps 0-1 |
| codec2 DATAC4 | 87 | 54 B | 5.17 s (burst 5.39 s) | 250 Hz | AWGN -7.4; MPP -4 (90 %) | step 0 |
| codec2 DATAC3 | 321 | 126 B | 3.19 s (burst 3.41 s) | 500 Hz | AWGN -3.5; MPP 0 (74 %) | step 1 |
| codec2 DATAC1 | 980 | 510 B | 4.18 s (burst 4.40 s) | 1700 Hz | AWGN +1.3; MPP +5 (92 %) | step 2 |
| our AFSK, Bell 103 300 baud (`packet/afsk.c`) | 300, no FEC | up to 256 B | | about 500 Hz | about +10 (guess) | stays for HF packet |
| our FSK, 100 baud 170 Hz (`fsk/fsk.c`) | 100, no FEC | | | about 300 Hz | about -10 (estimate from its header) | stays for NAVTEX, DSC |
| FreeDV 700D OFDM (in the image) | 25 bit/s of text bits | | 0.16 s | about 1100 Hz | about -2 (guess) | voice, not data |

- codec2 rows (checked 3 Dec 2026, `docs/reports/datac-host.md`): rate, bandwidth, frame and the MPP figures are published (codec2 1.2.0's `README_data.md`: its SNR is each mode's operating point on a multipath-poor channel, 1 Hz Doppler and 2 ms delay, with the share of packets received, not an AWGN floor). Payload a frame and burst length (frame with preamble and postamble) are measured; README_data's 56 B for DATAC4 counts the 2-byte CRC. AWGN is measured through codec2's `ch`, 20 bursts a point, 2 dB steps (1 dB for DATAC1): the lowest SNR with no more than 1 lost packet in 20; DATAC4 lost 19 of 20 at -9.4, DATAC3 20 of 20 at -5.5, DATAC1 20 of 20 at +0.3. DATAC0 and DATAC13 on AWGN: not measured yet.
- **Waveforms:** codec2's OFDM data modes (LGPL-2.1, fine in the GPLv3 fork), not a modem of our own. They reach 0 dB at 321 bit/s and -4 dB at 87 bit/s with LDPC and burst sync, and have years on air; a PSK or MFSK of ours would take months to match and talk to nobody. Our AFSK and FSK stay for packet, APRS, NAVTEX and DSC; VHF data keeps AX.25 at 1200 baud (`docs/reports/aprs-modem.md`, IL2P and FX.25 later).
- **The fork's codec2 is the 700D-era copy** (static reading: `freedv_api.h` ends at mode 7, 700D; codes `HRA_112_112` and `HRAb_396_504`; no DATAC modes, no burst mode). The data modes come from upstream codec2 pinned as a submodule (as ft8_lib is), built into a new `firmware/datac/`; the fork's 700D stays as it is.
- **Where:** on the radio. Only the radio's modem serves every link (Bluetooth carries no audio, `docs/link-plan.md`) and the radio alone. A browser modem (codec2 in WebAssembly on USB audio) reaches USB and the LAN only, so it isn't built: it's the fallback if DATAC1 misses the RAM, and a test bench. Audio as FreeDV's: the 48 kHz SSB path at 8 kHz, upper sideband on every band; codec2's clipper holds the peak-to-average near 8 dB (static reading, `OFDM_CLIP`).

### RAM and CPU on the H743
- The data modes are one more owner of the mode arena (256 KiB in SRAM1-3, `docs/reports/ft8-rx.md`): data, FT8 and FT4, JS8, WSPR, FreeDV and SSTV run one at a time. Idle listening runs the two signalling demodulators; a session runs its signalling mode and its data mode, since both ends know the step. The ARQ's own state and buffers, about 12 KiB (estimate), sit outside the arena.
- codec2 1.2.0 as it stands is over the arena in every mode but DATAC0 (measured on the host: the heap's high-water mark over open, one burst sent and one received, stack arrays not counted): DATAC0 262 KB (100 % of 256 KiB, 230 KB of it taken at open), DATAC13 382 KB, DATAC3 659 KB, DATAC4 782 KB, DATAC1 1265 KB. So job 2 has the receiver's buffers to fit as well as the LDPC decoder, in every mode, not only DATAC1.
- LDPC (measured on the host, `docs/reports/datac-fit.md` §3): codec2 rebuilds the code's graph in RAM for every frame, 12 bytes an edge (DATAC1: 36 864 edges), and 139 776 B of its state is a scatter-plot buffer for GUIs in every mode. `firmware/datac` gets a lean receiver state and its own layered min-sum decoder with int16 messages and the graph in flash, checked bit for bit against codec2's on the host. DATAC1 also needs DTCM as a second region beside the arena; whether the radio runs it or stops at DATAC3 is the owner's question (job 2 builds it last).
- Flash: codec2's OFDM and the code tables, about 120 KB of the 585 KiB free (estimate).
- CPU (`docs/reports/datac-fit.md` §1-2): listening costs more than receiving, since 93-100 % of the receive time is burst acquisition, which correlates the preamble in the time domain at every lag and frequency: about 3.2 times the M7's 400 MHz in every mode (estimate from instruction counts), so codec2's receiver as it stands cannot run on the radio. An FFT acquisition brings it to about 10 % (estimate); demodulation and the RX filter fit; LDPC is about 75 ms a DATAC1 frame at the usual iteration count, much more on a frame that fails, so it runs in the main loop with a cap, never the audio interrupt. Job 3 measures it on the radio.

### On air with FreeDATA and ARDOP
- **FreeDATA** (GPL-3.0) uses these same codec2 modes, so our radio would already speak its waveforms. Talking to it also needs its frame layer: frame types, callsign checksums, the session handshake, burst and ack layouts and speed levels, from its published protocol docs, pinned to one release, since its on-air frames have changed between releases (from memory: check). Cost: a frame adapter about the size of our frame code (M) and host tests on recordings from that release. Worth it later, not now: few stations, a moving target, and FreeDATA itself on a laptop already works through USB audio (the compatibility row, job 28). Our type byte is a table entry, so an adapter can be added without touching the session code.
- **ARDOP** through Pat: its own waveforms (4FSK, 4PSK, 8PSK, 16QAM in 200-2000 Hz) and its own protocol (the published ARDOP spec), nothing shared with codec2, so compatibility means ardopcf (MIT) whole: in WebAssembly in the browser (row 49's plan, USB and LAN only) or ported to the H743 (C; RAM and CPU unknown). Worth it, as the Winlink route rather than this ARQ: Winlink's HF gateways run ARDOP (section 3). Pat with ardopcf through USB audio and CAT is the compatibility test.

## 2. The ARQ

### Frames
Each frame is one codec2 data frame; codec2 adds a CRC16 and the LDPC code (the FEC), so a frame arrives whole or is dropped. Our header, big-endian: byte 0 the type (high nibble) and flags (low nibble), byte 1 the session (random 1-255).
- OPEN (signalling, 14 B): type, session, the target's call as a CRC24 (3 B), own call in full (up to 10 characters at 6 bits: 8 B), the steps it can receive (1 B).
- OPEN_ACK: type, session, the opener's CRC24, own call in full, the SNR it heard the OPEN at (int8, 0.5 dB steps).
- DATA (the step's mode): type with a "last" flag, session, sequence (u16: 33 MB at DATAC1), then 50, 122 or 506 B. Frame 0 is the descriptor: kind (chat, file, mail), u32 length, u32 CRC32 of the whole message, u32 message id (for resume), the name for a file, Crypt's header when sealed.
- ACK (signalling, 14 B): type (flag: "I have data"), session, u16 the first missing frame, u32 a bitmap of the 32 after it, int8 the burst's SNR, u8 the step it wants next, u8 the burst size it wants, 3 spare.
- CLOSE, CLOSE_ACK: type (CLOSE's flag "your turn"), session, own call in full, the CRC32 check's result. ID: type, own call in full, 4-character grid. BEACON: as ID, outside a session (a CQ). Type 15 is held for adapters.

### Turns, acks and retries
- The sending station sends a burst of 1-4 DATA frames back to back on one preamble; the receiving one answers with one ACK. Selective repeat over a window of 32 frames: the next burst sends the missing frames first, then new ones.
- No ACK within the burst's length, the ACK's and 2 s for two key-ups and sync (estimate; the PTT-to-RF time is measured in job 5): the sender repeats the unacked frames, up to 5 tries (setting), stepping down after the second. Five misses at step 0 end the session "lost": the message stays in the outbox, and the receiver keeps what it has.
- Resume: the receiver keeps a partial message by sender call and message id (the web app in IndexedDB; the radio alone, chat in RAM); a new session's descriptor with the same id gets an ACK starting at the first missing frame.
- Turns: a receiver with something to send sets "I have data"; when the sender's queue is empty it sends CLOSE with "your turn" and the roles swap in the same session, so chat runs both ways on one OPEN. A session with no frame for 60 s (setting) ends at both ends.

### Speed steps
- Step 0 DATAC4, 1 DATAC3, 2 DATAC1; signalling in DATAC13 at steps 0-1 and DATAC0 at step 2. A session starts at the step the OPEN_ACK's SNR allows. The receiver picks the next step from the SNR it measures: up after two bursts in a row with no loss and 3 dB above the next step's floor; down at once at 1 dB above this step's floor or less, a third of a burst lost, or a timeout. The margins are settings, tuned on air in job 6. Bursts grow to 4 frames while an over stays under 20 s (setting) and drop to 1 on any loss.
- Throughput (estimate: 3 frames a burst, 2.5 s of key-ups and ACK): DATAC1 1518 B in 15 s, about 100 B/s; DATAC3 about 30 B/s; DATAC4 at 2 frames about 7 B/s. A 1 KB chat takes 10 s to 2.5 min; a 20 KB mail with a picture 3.5 min at step 2, 11 at step 1.

### ID and the busy check
- ID: OPEN, OPEN_ACK, CLOSE and CLOSE_ACK carry each station's call in full, so every session starts and ends with both. A session longer than the ID interval (setting, 10 min) sends an ID frame at its next turn. Calls are never sealed. A CW ID at the session's end through `cwtext` is a setting, off by default.
- Busy check before any OPEN, BEACON or turn change: listen 3 s (setting); key only with no codec2 preamble found and the passband's energy under the noise floor (tracked over the last minute) plus 6 dB (setting). Busy: wait a random 2-8 s and check again, up to 10 times, then the app or screen shows "channel busy" and only the operator's press sends anyway. ACKs and bursts inside a session's turn don't check; the channel is the session's.

### Crypt and Hop
- **Crypt seals the message, not each frame.** The descriptor carries a version 3 header (cryptdata's 11 bytes: version and slot, key id, session) and the payload goes in 1 KiB chunks, each ChaCha20-Poly1305 with its own 16-byte tag (1.6 % more), nonce the session and chunk number, the last chunk flagged in the associated data so a cut message fails; the associated data also holds both calls. `firmware/cryptdata` gains version 3; version 2 stays for packet, APRS and JS8. The radio seals and opens chunk by chunk as the app streams the message, so the key never leaves it. Headers, calls, sequences and ACKs stay clear: the ARQ and the ID need them. With Crypt on for data and no valid key slot, the radio refuses to send and never falls back to clear; a sealed message without its key is kept as "sealed, key N" and opens once the key is loaded.
- **Hop:** a frame never straddles a hop. With Hop on, every over (a burst or an ACK) starts at a dwell edge on that slot's channel and holds one frame, so data needs dwells of the longest frame plus the guard: 6 s at step 0, 5 s at steps 1-2 (estimate). With a shorter dwell the radio refuses to open a session ("data needs a dwell of 6 s or more"). Both ends need the hop time base (`docs/hop-crypt-design.md` §3); each over takes a whole dwell, so throughput drops by about half (estimate).

### Choices made in job 4 (`arq-host`, where the above was silent)
- DATA's sequence counts 24-byte units, not frames, so a frame lost at one step can be sent again at another: the message on air is a 48-byte descriptor (units 0-1) and then the body, and a DATA frame holds 2, 5 or 21 units (48, 120, 504 B of the 50, 122, 506; the rest zero). The u16 sequence reaches 1.5 MB.
- ACK: byte 11 (one of the 3 spare) names the step whose frames the bitmap counts; bit i is the frame i + 1 frames past the first missing unit. 2 spare left.
- DATA's flag bit 1 marks the burst's last frame: the receiver answers at once; without it, one frame time and 1 s after the last frame heard.
- OPEN_ACK's flags are the steps its sender can receive. Every frame keeps byte 1 as the session (ID too; 0 in BEACON); signalling frames are 14 B, zero padded. Calls use 6-bit characters (0 none, 1-10 digits, 11-36 letters, 37 `/`, 38 `-`); the grid is 4 of them in 3 bytes.
- The CRC24 is CRC-24/OPENPGP of the call in capitals; the descriptor's length and CRC32 (IEEE) cover the body as sent, sealed when sealed. Descriptor: kind, flags (bit 0 sealed), length, CRC32, id, name length, name (22 B at most), Crypt's 11-byte header.
- The wait for an ACK adds 3 s (setting) for a weak frame's LDPC (`docs/reports/datac-fit.md` §2: 2.8 s at codec2's 100 iterations).
- Step floors are §1's MPP figures (DATAC4 -4, DATAC3 0, DATAC1 +5 dB); the session starts at the highest step whose floor plus the up margin the OPEN_ACK's SNR reaches, among the steps the receiver can take.
- The 60 s idle timeout counts frames sent as well as heard, so a sender ends through its tries, not the timeout. Body frames heard before this session's descriptor are not kept: the descriptor decides between resume and a new message. A CLOSE still unanswered after the tries ends the session as done (its message was acked).
- Crypt's version 3 associated data is the header, a last-chunk byte (1 or 0), then the sender's and the receiver's calls, 10 bytes each in capitals, zero padded; an empty message is one empty chunk and its tag. A message without its key reports the key id it needs.
- The ID frame goes as an over of its own, just before the station's next over, once the interval has run since the session opened or since its last ID.
- Busy: the caller says busy or clear; the ARQ keys after 3 s clear. After the 10th wait it holds, with no idle timeout, until the operator's press. The check also covers the new sender's first burst after a turn change; CLOSE and ACKs, inside the session, aren't checked.
- (arq-lean) A station keys no sooner than 500 ms (setting) after the last frame it heard: the decoder hands a frame over before its burst's postamble ends, and the far end needs its TX to RX turnaround (100 ms each way in the host test, an estimate until job 5).
- (arq-lean) The receiving side's store of held messages has a set count of slots in the caller's memory, each a message buffer and its map; a new message takes a free slot, else one whose message is whole (already handed over), else the one least recently resumed, whose partial message goes.
- (arq-lean) Sealing as the app streams a message holds one 1 KiB chunk of plaintext at most: a full chunk is sealed once more data follows it, the last one when the message is queued; the bytes are the same as a message sealed whole.

## 3. The apps

### Web app: a Data view
- Chat: conversations by call, the session on top (step, SNR, bytes, B/s), stations heard from OPEN, ID and BEACON frames.
- Files: send to a call with progress and resume; received files saved through the browser's download.
- Mail: a mailbox in the browser (IndexedDB: inbox, outbox, sent, drafts), plain text with attachments; mail to a call goes radio to radio over our ARQ, waiting in the outbox until the operator sends or the station is heard.
- Bulk data over the link, paced as SSTV_PUT is: the radio names the next offset it wants in ARQ_STATE and keeps 4 KiB ahead (40 s at DATAC1, estimate); it pushes received bytes to the app, which confirms them so the radio frees its buffer. Bluetooth's 11 520 B/s is about 100 times DATAC1.
- **Mail to the internet only through a station that gates it.** Two routes:
  1. Winlink: its gateways are already on air. The web app speaks Winlink's B2F exchange (published; Pat, MIT, as a reference) over VHF packet (our TNC, AX.25 at 1200) or HF ARDOP (ardopcf in the browser, row 49). It needs the owner's Winlink registration, the password typed by the owner and kept in the browser only. That is the Winlink row's own job, after this one.
  2. A gateway of ours: a station with internet turns on "gate mail" and relays between our ARQ and email. A page can't speak SMTP or IMAP, so it needs a mail service with a JSON API the page may call (JMAP, RFC 8621, with cross-origin access: which providers allow it is unchecked) or a small program beside the page on that one station. It also needs an allow list of calls, a daily cap per call, the gateway operator's own address as the sender, and replies routed back by call. Not planned unless the owner asks.

### The radio alone
- Chat on the screen, typed on the keypads with T9 (84), laid out as the JS8 screens (coverage row 36): a list of calls heard, a conversation pane of about 10 lines of 40 characters on the 320x240 screen at an 8x16 font (estimate), and a status line (call, step, SNR, frame x of y). The screen takes it. Messages up to 2 KiB; the last 8 KiB of chat in RAM, lost at power off until a later job keeps it in the SPI flash. Files and mail need the app.

## 4. The work

| # | job | size | needs the owner for | protocol it adds |
|---|---|---|---|---|
| 1 | `datac-host`: upstream codec2 pinned as a submodule; `firmware/datac`: DATAC0, 1, 3, 4, 13 send and receive with burst sync and our compact LDPC decoder; host tests against codec2's own tools bit for bit, each mode's floor on AWGN and fading against the published table, its arena RAM and cycles | L | nothing | none |
| 2 | `datac-lean`: the modems fit the radio, on the host (`docs/reports/datac-fit.md`): burst acquisition by FFT correlation with codec2's fine search kept, checked against codec2's detector on the same captures (timing, frequency, detections, false alarms); our int16 layered min-sum LDPC, index tables in flash, early stop and an iteration cap, its decisions checked against codec2's; a lean receiver state (no modem stats, the burst buffer as int16, no malloc a frame), every buffer from the arena, DATAC1's LDPC from a data-only region in DTCM; host tests: each mode's packet error rate on AWGN and fading against codec2's, RAM by caller and M7 cycles from `objdump` in the table | L (170-240 agent calls, guess, in three steps: acquisition, lean state, LDPC) | answers to `datac-fit`'s questions | none |
| 3 | `datac-radio` (fork): job 2's receiver on the radio, receive only: audio from the codec path, run from `UiDriver_TaskHandler_HighPrioTasks` as FreeDV is, the arena's owner (and DTCM); acquisition, demodulation and LDPC timed with the DWT cycle counter, idle and receiving, each mode | M | a receive test with them there: bursts from a second station or a laptop | none |
| 4 | `arq-host`: `firmware/arq`: frames, session, ACKs, retries, steps, turns, resume, ID timer, busy hook; cryptdata version 3; host tests with two stations over job 1's modems on simulated channels (loss, lost ACKs, fades, a cut message, a wrong key) | L | nothing | none |
| 5 | `arq-glue` (fork): the modem in the audio path, PTT, the arena owner, the busy detector, the menu rows (ID interval, busy wait, retries, top step, listen for sessions) | M-L | a receive test with them there; a TX test into a dummy load, their OK for each key-up | 1.4: ARQ_STATE 0xC0 (R), ARQ_SEND 0xC1 (C: target, kind, length, name, sealed), ARQ_PUT 0xC2 (C: offset, bytes), ARQ_RX 0xC3 (R: offset, bytes), ARQ_CTL 0xC4 (abort with no control needed, listen on or off, confirm received bytes), ARQ_HEARD 0xC5 (R); capability bit 27 (ids and bit checked free first) |
| 6 | `arq-web`: the Data view (chat, files, mailbox, resume); the demo radio plays a far station; web smoke checks | M | nothing | uses job 5's |
| 7 | `arq-radio`: the chat screen with T9 | M | a look at the screen on the device | none |
| 8 | `arq-air`: two stations on air: steps, busy check, ID, Crypt and Hop, the margins tuned | M | a second station and each key-up's OK | none |

Later, each the owner's call: the FreeDATA adapter (M), Winlink's B2F (row 49's own design), a gateway of ours.
