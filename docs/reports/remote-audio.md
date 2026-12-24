# Remote audio: what the radio's USB sound does, and the plan

21 Dec 2026, job 11 of the USB control plan (#237, `docs/reports/usb-control-plan.md` on `usb-control-plan`, lines 15 and 50). Read from the code at master 642cfbdf; no radio, no build. Paths under `uhsdr/mchf-eclipse/` unless they start with `firmware/` or `docs/`.

## 1. The radio's USB sound today

**The device.** One composite device: CDC-ACM serial and a USB Audio 1.0 sound card, registered at start (`basesw/ovi40-h7/Src/main.c:190`, `drivers/usb/app/usb_device.c:63`). 48 kHz (`basesw/ovi40-h7/Inc/usbd_conf.h:107`), 16-bit, 2 channels in and 2 out at the same rate (`drivers/usb/device/class/AUDIO/Inc/usbd_audio_cdc_comp.h:57-64,82`). The stock V3.7.6 device has the same shape (`docs/stock-firmware.md:212`). The link's audio bit 8 stays off on USB (`drivers/pmr171/pmr171_oproto_glue.c:62-64`): the protocol's AUDIO message (0x70, 48 kHz 16-bit mono, 10 ms a frame) is for the LAN only (`docs/protocol.md:27,73`).

**What the computer hears in receive.** The "USB to the PC" setting (`firmware/settings/settings.c:412`, default "receive audio", `drivers/ui/ui_configuration.c:644`) picks it, whatever the TX audio source (`drivers/audio/audio_driver.c:2602-2608`):
- receive audio: the demodulated audio of every mode, times `rx_gain[RX_AUDIO_DIG]`/31 (`audio_driver.c:2916,2966-2980`). That gain is the computer's own volume control on the stream (`drivers/usb/app/usbd_audio_if.c:547`), 16 at start (`uhsdr_main.c:214`, `ui_configuration.h:81`). The radio's volume and its speaker mute act on the speaker only (`audio_driver.c:2906-2950`), so the USB level doesn't follow the volume knob.
- I/Q for SDR: the raw I/Q pair instead (`audio_driver.c:2636-2643`).
- Not known: the left channel carries `a_buffer[0]` and the right `a_buffer[1]` (`audio_driver.c:2973-2974`); outside the stereo modes the demodulated audio is in `[1]` (the anti-alias filter runs on `[1]` alone, `audio_driver.c:2571`), and what `[0]` then holds was not traced. Whether FM's closed squelch reaches USB as silence: not traced. Row R2 settles both.

**What it hears while transmitting.** UHSDR's "TX audio via USB" (`ts.stream_tx_audio`) is hidden (`development/hidden-settings.md:46`); nothing but the hidden UHSDR menu sets it (`drivers/ui/menu/ui_menu.c:3069`, grep). At 0 (off) the TX path queues nothing (`drivers/audio/tx_processor.c:1096-1099`) and the IN endpoint sends silence packets (`usbd_audio_cdc_comp.c:323-326`). Whether `ts` (`hardware/uhsdr_board.c:51`) starts zeroed on this board was not checked: R2 reads it by probe.

**Does audio from the computer reach the transmitter?** In the code, yes, when "TX audio from" is "USB audio". The row (`settings.c:190`, options at `settings.c:50`: mic, line in left, line in right, USB audio, USB I/Q) is `ST_R_MIC_SRC`, i.e. `ts.tx_audio_source` (`drivers/pmr171/pmr171_uiapps_glue.c:427`). With USB audio or USB I/Q the TX source buffer is the USB stream (`tx_processor.c:979,990-998`); the radio takes packets from the computer in TX only then (`usbd_audio_if.c:367-368`; in receive it drops them).
- SSB: `tx_processor.c:1050-1057`, the USB stream as the voice. AM: `:1066`. FM: `:1079` (an APRS send replaces it, `:1077`). FreeDV: `:1026`.
- Digital modes: RTTY and PSK make their own audio (`:1032,1037`); CW ignores it (`:1043-1045`). FT8, FT4, JS8, Olivia and SSTV sends need the source on USB audio and replace the stream (`:999-1001`; `docs/protocol.md:90,98,114`).
- USB I/Q: the computer's stereo pair goes out as I and Q, except in CW, tune and PSK (`tx_processor.c:1008`).
- Level: with USB audio the gain is 1 (`tx_processor.c:392-395`), and our compressor is skipped (`:481-483`); `TxProcessor_FilterAudio` gets a flag set only for other sources (`:479`), not traced further. The "Line in gain" row (`settings.c:193`) writes `tx_gain[3]` while the source is USB (`pmr171_uiapps_glue.c:429`), as does the computer's volume control on the out stream (`usbd_audio_if.c:462-463`). That value reaches only the codec's line-in gain, through a condition that was always true when this was traced (`drivers/audio/codec/codec.c:490`, `!= DIG || != DIGIQ`); #248 (usb-gain-fix, merged 22 Dec) made it `&&`, so on USB audio the row no longer reaches the codec. As traced, the computer's sample level alone sets the TX level from USB, and the row does nothing then.
- VOX: with VOX on and the source on USB, audio from the computer keys TX by its level (`drivers/pmr171/pmr171_vox_glue.c:30-45`; off by default, `docs/stock-firmware.md:128`).
- On air, SSB: confirmed on Aram's bench (20 Dec 2026, master a972d84a and later the tx-readout-198 image; his write-ups, not in this repository): "TX audio from" on USB audio, a computer's 1 kHz tone keyed over CAT gave USB TX on every HF band, 1.18 W on 40 m and 2.52 W on 20 m at step 10, 15.1-19.1 W at step 25 at 12.0 V, about 70 key-ups, no trips; the 700/1900 Hz two-tone runs used the same path. Not checked there: level and ALC against the input level, receive audio quality, LSB, AM, FM. Row T1 still covers those modes.

**Stock.** The same sound card, with a USB/SDR output choice (`docs/stock-firmware.md:148,209`), a TX audio source byte read as 2 (USB I/Q) on one unit (`:98`), VOX on USB audio (`:128`). The stock LAN carried audio by UDP through the maker's cloud (`:250`).

## 2. The app today, and the design for job 11

**Today.** No sound-card code: the app's Rust side is the serial bridge (`app/src/serial.rs`; dependencies tauri, serialport, serde in `app/Cargo.toml`), and the page uses Web Audio only to play the Koch trainer's CW (`web/app.js:857-863`). `docs/app-design.md:15-16,57` lists which browsers can open the radio's sound card in and out.

**Design** (on the hub, job 7, and the LAN remote, job 9):
1. Capture: the hub opens the radio's sound card on the local computer with cpal, 48 kHz 16-bit stereo, and keeps the channel R2 shows carries the audio. Device choice: the one whose name holds "PMR-171", else the user picks (the name each OS shows is not known: R1).
2. To clients: AUDIO 0x70 gains format 2, one Opus frame of 20 ms, 48 kHz mono, about 24 kbit/s (a protocol minor, with codec vectors). The page at the computer may take format 1 (raw, 96 KB/s, as the LAN). Every client in the session gets receive audio, guests included (#246 roles).
3. TX back, only from the client holding control while its PTT is on: the hub decodes into a jitter buffer and writes to the radio's sound card. Everything else is dropped: a guest's audio, a client without control, audio with PTT off. The hub stops writing the moment PTT ends, the 1000 ms repeat lapse ends it, or the radio pushes PTT_STATE off, so VOX can never key from leftover audio. Before passing voice the hub reads "TX audio from" (SET_GET); on anything but USB audio it tells the remote its audio isn't on the air (question 1).
4. Unkey order: the remote sends its last frame, then PTT off; the hub plays out what it holds (capped at 200 ms) and then sends PTT off. The PTT repeats (250 ms) and the radio's 1 s keep-alive ride the control path and never wait on audio.
5. Latency targets for the LAN, one way, to be measured in job 11a, not measured here: capture 20 ms, Opus 20 ms frame plus the codec's lookahead, network under 5 ms, jitter buffer 40-60 ms, playback 20 ms, the radio's own out buffer 16 ms (16 packets of 1 ms, `usbd_audio_if.c:157-159`): under 150 ms. Internet figures wait on job 12.

**Libraries** (licences read from crates.io and opus-codec.org, 21 Dec 2026; all GPLv3-compatible): cpal 0.18.2 Apache-2.0 (audio in and out); opus 0.4.0 MIT/Apache-2.0, or audiopus 0.2.0 with audiopus_sys 0.2.2, ISC (bindings); libopus BSD; ringbuf 0.6.0 MIT or Apache-2.0 (the jitter buffer); for job 9, tokio-tungstenite 0.29.0 MIT and rustls 0.23.46 Apache-2.0, ISC or MIT. Whether cpal opens a USB card on Android was not checked (`app-design.md:57` keeps AudioRecord as the fallback).

## 3. Radio rows

Receive only (no OK needed beyond the standing one):
1. R1: plug in; the descriptors (48 kHz, 2 channels, 16-bit, each way) and the device's name on Linux.
2. R2: "USB to the PC" on receive audio; record 10 s each in USB, LSB, AM, FM (squelch open, then closed) and CW, the radio's volume at 0: level present and the same at volume 0; left against right; probe reads of `ts.stream_tx_audio`, `rx_gain[RX_AUDIO_DIG]`, `pmr171_usb_sdr`.
3. R3: change the computer's volume on the stream: `rx_gain[RX_AUDIO_DIG]` follows and the recorded level with it.
4. R4: in receive, VOX off, "TX audio from" on USB audio, the computer plays a tone to the radio: the out buffer's fill stays 0 (`usbd_audio_if.c:367`) and the radio stays in receive.

TX, a later sitting under the TX rules (ham bands, lowest power):
5. T1: "TX audio from" on USB audio, USB mode, the computer plays 1 kHz at -20 dBFS, a 3-5 s key-up by Hamlib: forward power with the tone against silence. Then LSB, AM, FM.
6. T2: as T1 at two "Line in gain" values: power should not change (`codec.c:490`, now `&&` since #248).

## 4. Jobs that follow

- 11a remote-audio-rx (on 7): capture, Opus, AUDIO format 2 with vectors in C, Python and JS, the page's player; remote playback on 9. Host: cargo round trips, the jitter buffer, guests hear. Radio: R1-R3. About 60 calls.
- 11b remote-audio-tx (on 11a and 9): the TX gate, the play-out before PTT off, the source check. Host: cargo tests (no audio out unless the holder is keyed; out stops at the lapse; a guest's audio dropped). Radio: R4, then T1. About 50.
- 11c usb-gain-fix (done: #248, merged 22 Dec; firmware, small): `codec.c:490` to `&&`, and the "Line in gain" row on USB audio shown as set by the computer. Host: the settings test. About 15.
- Together about 125 calls, more than the plan's 80.

## Questions

1. Remote voice needs "TX audio from" on USB audio, which takes the radio's own mic off voice TX. Should the hub, for a full-role remote, switch it to USB audio at the remote's key-up and back to what it was at unkey? Recommend yes. No answer: the hub refuses remote voice while it isn't on USB audio and tells the remote to change it. **Answered (the owner, 21 Dec 2026): yes.**
