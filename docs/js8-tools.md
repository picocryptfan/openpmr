# JS8 tools: CommStat, JS8Spotter, JS8-Tactical and Subspace Edition

Research for brief `docs/briefs/js8-tools.md`, 15 Dec 2026 (UTC). Dates are from the GitHub API (`api.github.com/repos/<repo>` and its `/releases`) on that day; everything else names its page or file. "Not found" means looked for and not there. No project's code was copied; one source zip (JS8Spotter 1.20) was downloaded to read its licence, then deleted.

## The four side by side

| | CommStat | JS8Spotter | JS8-Tactical | JS8Call Subspace Edition |
|---|---|---|---|---|
| What | Group status board for JS8Call: StatReps, alerts, messages, check-ins, map | Keyword watcher and form tool for JS8Call traffic | A whole JS8 station on Android (a JS8Call fork with its own modem) | A JS8Call fork with a faster, clock-free mode (Subspace), relay mesh, JTTY |
| By | Manuel Ochoa N0DDK; from W5DMH's CommStatOne, then KD9DSS (README) | Joe Lyman KF7MIX; Stephen KN4AM maintains since Aug 2026 (sitrepnet.com/js8spotter) | GitHub `s2underground`, author "S2 Underground" (README Obtainium link); no person named; code written by Claude at the maintainer's direction (README) | `avantol`; WM8Q in a web search summary, not on any page fetched |
| Source | github.com/CommStat/CommStat (fork of W5DMH/commstatone) | kf7mix.com/files/js8spotter/js8spotter-120_src.zip; no public repo found | github.com/s2underground/JS8-Tactical | github.com/avantol/Subspace-Edition |
| Licence | GPL-3.0 (API) | MIT, "Copyright 2026 Joseph D Lyman KF7MIX" (headers in the zip) | GPL-3.0 (API) | GPL-3.0 (API) |
| Into our GPLv3 app | code and ideas | code and ideas, MIT notice kept | code and ideas | code and ideas |
| Latest release | v5.9.2, 27 Nov 2026 | 1.21.0 on sitrepnet.com, date not given; 1.20 on 10 Aug 2026 (kf7mix.com) | v1.2.0-alpha.8, 11 Dec 2026 (prerelease) | v4.1.0.529 in the main repo, 7 Mar 2026; v4.1.0.502 in `Subspace-Edition-Magnet`, 15 Oct 2026 |
| Last push | 12 Dec 2026 | not found | 14 Dec 2026 | 5 Dec 2026 |
| Talks to JS8 by | JS8Call TCP API, port 2442 (`js8_tcp_client.py`), up to three JS8Call instances; plus its own internet "backbone" server | JS8Call TCP API 2442 (settings in `js8spotter.py`); SQLite store | Its own modem: JS8Core (submodule `JS8Call-improved/JS8Core`) through JNI (`docs/ARCHITECTURE.md`); CAT by Hamlib, rigctld, serial, Bluetooth | Is JS8Call; TCP API 2442 with all old commands unchanged and new ones (`docs/API_SUBSPACE_EXTENSIONS.md`) |

## Features, one line each

**CommStat** (README; formats from `statrep.py`, `alert.py`): AmRRON StatRep 5.1 with twelve category scores, sent as `CALL: @GROUP ,GRID,SCOPE,ID,STATUSES,REMARKS,{&%}` (`{F%}` when forwarded, `{&%3}` over the internet); all green compresses to `+`; group alerts in Yellow, Orange, Red, Black; direct messages with a contacts roster; net check-ins; email and SMS through the APRS gateway; live map, offline too; QRZ lookups; groups; RFI watch and watch lists (file names `rfi_watch_floor.py`, `watchlists.py`); band conditions and news feeds; every item sent over both radio and backbone with duplicates dropped; update checks through the backbone.

**JS8Spotter** (sitrepnet.com/js8spotter, kf7mix.com): keyword searches on RX.ACTIVITY, RX.DIRECTED and RX.SPOT; profiles with background scan and alerts; expanded auto-responders and an "expect" window; micro forms (MCForms, `forms/MCF1xx.txt`) ending in a datecode such as `#KXDP`; APRS commands; map and waterfall views; auto TX timing; CommStat group setting; starter-pack import; SQLite export.

**JS8-Tactical** (README, releases): traffic rolled up by station, group and #tag with resend requests; relay finder; store and forward (`MSG TO:`, `QUERY MSGS`, `QUERY MSG n`) that desktop JS8Call reads; digest of traffic while away; reports (SITREP, SALUTE, SPOT, check-in, POSREP) written, sent or scheduled; #JAM interference reports in plain JS8 text and an interference watch (alpha.5 notes); net switcher by UTC schedule; map with heard paths and VOACAP propagation; team roster with per-band reach; GPS clock; RTL-SDR and Airspy receive-only; read-only mesh web dashboard; ATAK CoT out over UDP; optional on-phone AI summaries; diagnostics that mask calls and grids. It says everything it sends is ordinary JS8.

**Subspace Edition** (README, release notes, `docs/subspace-mode-whitepaper.md`): Subspace mode; JTTY across the whole waterfall; HAIL (a waterfall logo and chirp); ARQ for messages and files; ICS-213 forms; tribbleNet multi-hop relay, manual or automatic routes; spots map; phone remote; Meshtastic gateway; API extensions (`TX.SEND_CHUNKED`, `TX.REACH`, `MODE.SET_ARQ`, `RX.GET_SPOT_MAP` and more).

## Subspace on air
- Subspace mode is FT2-style: 4-GFSK, 41.67 baud, about 150 Hz wide, 103 symbols (16 Costas sync, 87 data), 2.52 s of signal in a 3.75 s period, LDPC(174,91) carrying a native 72-bit JS8 payload, about 19.2 bit/s, decodes measured to -21 dB (whitepaper; `JS8_Mode/ft2_modem.h`, `JS8Submode.cpp` "4-GFSK (4 tones, not JS8's 8)"). It syncs on the signal, not the clock (`FT2OnsetDetector.cpp`; js8ss.com).
- Plain JS8Call can't decode Subspace-mode frames; both ends need Subspace Edition (whitepaper, "What You Give Up"). Normal, Fast, Turbo and Slow are still there (`JS8Submode.cpp`), so it talks plain JS8 with everyone else (js8ss.com). An `Ultra` submode is listed in the same file: not found what it is.
- JTTY: 59 symbols of 384 samples at 12 kHz, 4 tones at 31.25 Hz, 125 Hz wide, not slotted (`JS8Submode.cpp`).
- Not found: the on-air layout of HAIL, typing, ARQ and route frames, and how a Subspace station finds another. `docs/protocol-comparison-jimp-vs-subspace.md` and `docs/jtty-reference` in their repo were not read.
- For us: the LDPC(174,91) code is FT8's, which our ft8_lib port has; new are the 4-GFSK modulator, the clock-free onset detector, the 72-bit framing and the message layer (HAIL, ARQ, routes). Whether the continuous decoder fits the radio's CPU and RAM beside the rest is not known; job 7 measures it. A laptop or phone could decode it from the radio's USB audio instead.

## What our JS8 should carry as standard
Our app talks to the radio over our own protocol (`web/js8.js`: JS8_LIST, JS8_MSG, JS8_TABLE, JS8_SEND), not the JS8Call API. Nothing named "Digital views" was found in `web/` or `docs/`; "app" below means the JS8 panel (`web/js8-ui.js`) and the views grown from it.

| Feature | From | Goes in |
|---|---|---|
| StatRep board, send and receive, CommStat format and `+` all green | CommStat | app; radio shows a received StatRep as a message |
| Group alerts by colour, group lists, check-ins | CommStat, JS8-Tactical | app; radio shows alerts on screen |
| Forms: SITREP, SALUTE, SPOT, POSREP, check-in, ICS-213, MCForms, with an on-air preview | all four | app writes; radio sends and stores like any message |
| Store and forward: `MSG TO:`, `QUERY MSGS`, `QUERY MSG n`, holding for others | JS8-Tactical (JS8Call's own commands) | radio (it keeps the inbox now) and app |
| Keyword watches with alerts, profiles, search over saved traffic | JS8Spotter | app; radio can flag a call or word on screen |
| Auto-responders and expect rules | JS8Spotter | radio (it does the sending), set from the app; off by default |
| Traffic rolled up by station, group and #tag; digest; resend requests | JS8-Tactical | app |
| Map of heard stations and paths; team roster with last heard | CommStat, JS8-Tactical | app |
| #JAM reports and interference watch | JS8-Tactical | app; radio measures the noise floor |
| Net switcher on a UTC schedule | JS8-Tactical | radio (it tunes), schedule set in the app |
| APRS commands, email and SMS through the APRS gateway | CommStat, JS8Spotter | app writes; radio sends |
| JS8Call TCP API (2442) on the laptop, so CommStat and JS8Spotter run against our radio as they are | CommStat, JS8Spotter use it | laptop app (a browser can't listen on TCP) |
| Subspace mode, HAIL, ARQ, relay routes | Subspace Edition | after job 7: radio or app decoder |

Left out unless the owner says: CommStat's internet backbone (sends traffic to a server we don't run), on-phone AI summaries, ATAK output.

## Keeping JS8-Tactical current
JS8-Tactical is an Android app in Kotlin and C++; our app is JavaScript, so its code mostly can't be dropped in. What we take is formats and ideas.
- **Pinned reference (recommended):** `third_party/js8-tactical.pin` with the tag and commit we last read; `tools/upstream-check.sh` asks `https://api.github.com/repos/s2underground/JS8-Tactical/releases?per_page=1` (prereleases included) and prints any newer tag and its notes link; run by the daily job. A new tag is read, and what we take is ported with tests. The same script can watch CommStat, Subspace Edition and JS8Core.
- **Mirror (needs the owner's word: a public fork under their account):** `gh repo fork s2underground/JS8-Tactical --clone=false`, then to update, `gh repo sync picocryptfan/JS8-Tactical --source s2underground/JS8-Tactical`. A fork adds nothing we use and is a public act.
- Credit text, in `README.md` credits and the app's About: "Features and message formats adapted from JS8-Tactical by S2 Underground (github.com/s2underground/JS8-Tactical, GPLv3), CommStat by Manuel Ochoa N0DDK and earlier W5DMH and KD9DSS (GPLv3), JS8Spotter by Joe Lyman KF7MIX (MIT) and JS8Call Subspace Edition by avantol (GPLv3). JS8Call by Jordan Sherer KN4CRD." Any MIT code taken keeps its notice.

## Jobs, in order
1. `js8-formats` (Sonnet, 30 calls): `docs/js8-formats.md`, each on-air format exactly, from the source: CommStat StatRep, alert, group message, check-in; MCForms and datecodes; JS8-Tactical reports and #JAM; store-and-forward commands. With sample lines for tests.
2. `js8-forms-web` (Opus high, 50): the formats codec in `web/` with host tests; StatRep board, alerts, forms editor with preview, in the JS8 panel.
3. `js8-watch-web` (Opus high, 50): keyword watches, profiles, traffic roll-up, digest, roster, map of heard stations.
4. `js8-store-forward` (Opus high, 50, fork too): `MSG TO:` and `QUERY MSGS` on the radio's inbox; auto-responders off by default, set from the app.
5. `js8-api-bridge` (Opus high, 50): JS8Call TCP API on 2442 in the laptop app over our protocol; CommStat and JS8Spotter run against the demo radio.
6. `upstream-check` (Sonnet, 15): the pin file, `tools/upstream-check.sh`, credits in README and About.
7. `subspace-study` (Opus xhigh, 40): read their whitepaper, protocol comparison, JTTY reference and API extensions; the frame layouts of HAIL, ARQ, routes; cost of the FT2 decoder on the radio against the app; a design.
8. Subspace build: sized by job 7.

## Measuring our decoder
`tools/js8/rx_truth.py` runs JS8Call's own decoder (built from the submodule, without its screens) and ours over the same recording, or over a synthetic mix at known SNRs, and prints how many frames each found. Its help text has the options. It needs Qt 6 Core, FFTW and Boost's headers on the computer; what was received stays in the work folder, which must be in no git work tree and open to you only. JS8Call's reported SNR and the SNR of the mix are different scales: at -15 dB in 2500 Hz of white noise JS8Call reports about -22, ours about -18.

What it and a second harness measured on the computer on 23 Dec 2026, against JS8Call's decoder at the same depth, on steady frames in white noise:
- **Normal:** half the frames are found at -19.4 dB, JS8Call's at -19.5 dB, ours before #370 at -18.9 dB. With two paths 1 ms apart and 0.5 Hz of spread: -16.9, -16.6 and -15.8 dB.
- **Slow:** about 1 dB behind JS8Call before its own window (the first figure, 1.5 to 2 dB, came from 50 frames a cell). Slow has one spectrogram bin a tone, as two don't fit the RAM. The window of 0.75 - 0.25 cos gives back a little under 0.3 dB: of 750 frames at -22, -21.5 and -21 dB, 223, 355 and 481 found, against 154, 281 and 413.
- **Fast:** ours found more than JS8Call's (102 of 150 at -17 dB, against 59), so there JS8Call is a comparison, not the truth.
- **False frames:** none, from either, in an hour of noise.

### Slots lost, and a full band
The radio stamps its audio to the millisecond, and Fast and Turbo have a row for every sample of their slot. A slot that began a millisecond into its first block never filled, so about 4 slots in 10 were lost, and no counter showed it. The engine now counts samples from the slot's start and puts each row at its own time, as FT8 and FT4 do. Samples that never came are silence, and a slot missing more than a tenth of them is given up. A slot keeps the clock it started with, so a small clock step or midnight loses none.

`tools/swd/run.py diag` prints the slots since the submode was turned on, those decoded, and those lost with their cause: TX, late, dropped (the last decode ran on), short (samples missing, or a new clock) and no sample at all. The lost count is what is left over, so a cause nobody thought of shows as "no reason".

The candidate list holds 250, where 60 let a full band's strong frames keep the weak ones out. On the radio Normal then takes 261,776 of the mode arena's 262,128 bytes, so 352 are left. A build that doesn't fit stops.
