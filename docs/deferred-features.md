# Features left out for now

Every feature left out for now, one line each: what it is, where it was decided, and what brings it back. Nothing here is dropped; read this whenever a phase, roadmap or release is planned (the owner, 15 Dec 2026: "do not forget any of the features we left out for now. Do not lose them !!!!!").

## JS8 and the tactical tools

- **ATAK output** (sending what JS8 hears to ATAK). Left out 15 Dec 2026 02:40 UTC, `docs/design/js8-tactical.md` § 6 question 7. Back: after our own JS8Spotter set (§ 4's jobs) is built, or on the owner's word.
- **Mesh dashboard** (a view across mesh-linked stations, as JS8-Tactical's roadmap has it). Left out with ATAK output, same place. Back: as above.
- **AI summaries** of the traffic heard. Left out with ATAK output, same place. Back: as above.
- **JS8Call API bridge** (other JS8 programs driving our radio through JS8Call's API). After our own JS8Spotter set, 15 Dec 2026 02:40 UTC, `docs/design/js8-tactical.md` § 6 question 8 (the owner, 01:36 UTC: "build them ourselves if possible"). Back: when that set is done.
- **CommStat's features** (StatRep board, alerts, its own screens past what the tactical set covers). Lowest priority, 15 Dec 2026 01:36 UTC (the owner: "Commsat is low priority but js8spotter features are of a high priority"), `docs/js8-tools.md`. Back: after the JS8Spotter set.
- **A public mirror of JS8-Tactical** under the owner's GitHub account. `docs/js8-tools.md` (Mirror). Back: the owner's word only; it would be public.

## Subspace and JTTY

- **Subspace decoded on the radio itself**: app first, the radio only if it fits. 15 Dec 2026 02:40 UTC, `docs/subspace-study.md` § 5 question 1. Back: the `subspace-radio-time` job's timing of the M7 decode.
- **Visible Hail bolt pictures**. Later, after Subspace works with stock stations, same place, question 3. Back: `subspace-onair` passing.
- **JTTY**. After Subspace, same place, question 4. Back: Subspace done; then job 7 (`jtty`).
- **Subspace TX on air**: receive-only first, TX only with the owner there. Same place, question 5. Back: receive-only decodes matching stock Subspace stations, and the owner at the radio.

## Firmware

- **Our own bootloader**: the owner wants one some day; until then sector 0 stays untouched (CLAUDE.md, device rules). Back: the owner's word.
- **Hidden or removed settings** (held for risk, or dropped as unused): `development/hidden-settings.md`, one list, not copied here.
- **Parked items** (dial lock and the key plan's other hold changes, the blocky zoomed waterfall, hopping and encryption on-air tests, our own ARQ data, internet remote before Beta 1, the web demo try, GPLv3 letters): `STATUS.md` § Parked (lines 84-92). The owner parked them; nobody raises them again until the owner does. The key plan's matching "Not now" list is `docs/keys-plan.md:15-16`.
- **USB stick flashing**: held until flashing from the app works. 3 Dec 2026 about 15:53 UTC, `STATUS.md:78` (the owner: "I think we will hold off on USB flashing until we can do it via an app on the phone or PC"). Back: app flashing works. Not settled: the Queue's "USB updates" entry says the stick is built and never run on the radio, so whether the hold still stands is not known.
- **Stock-user-store backup and restore, then moving the combined store to sectors 14-15** (flash design's option B). "B, later", `docs/flash-design.md:53` and `:68` (the owner said yes to a design for more flash room, 7 Dec 2026, `STATUS.md` Queue). Back: when bank 1 needs the room; first `stock-backup` (read only).
- **Sealed JS8, sealed CW letter groups, Stock order for encryption** (hop and crypt design's later list). `docs/hop-crypt-design.md:154`. Back: JS8 send exists; Stock order only with a stock radio to test against.
- **TBR-119 and Q900 support**: flashable later, once a unit can be read and tested (the owner, 28 Nov 2026), `docs/roadmap.md:140` (item 72), `docs/release-1-roadmap.md:51`. Back: a unit to test. Until then per-model facts stay in tables keyed by model id.
- **`uhsdr/` as a submodule of this repository**. `docs/roadmap.md:142` (item 74). Decision date and what brings it back: not known (the item states neither).
- **Calibration editing in the Settings app** (frequency, S-meter, power and SWR trims, IQ): read only now, editing "later with its own design". `docs/settings-app.md:183` (question 2; its default if unanswered). Whether the owner answered: not known.
- **RDS on the broadcast FM screen**: left out because the chip's part is not confirmed. `docs/reports/fmapp.md:10`. Back: the chip's part confirmed and RDS present.

## Digital modes

- **M17 on the radio**: status "not planned". `docs/coverage.md:43` and `docs/roadmap.md:143` (item 83, under Later). Back: the owner's word; OpenRTX's stack and a flat FM path to check first.
- **DMR, D-STAR, Fusion, P25 and NXDN**: under Later in `docs/roadmap.md:139` (item 71). DMR means driving the fitted SCT3258 module over its GPIO host port; the design and jobs are `docs/dmr-design.md`. The other four have no source named there. Back: not known (no date or trigger is written).
- **Winlink through Pat and ARDOP, Mercury and XARA**: status "not planned". `docs/coverage.md:49` and `:51`. Back: the owner's word. VARA and VarAC (`:50`, `:53`) are closed with no public specification: not buildable.
- **Olivia, Contestia, MFSK, THOR and DominoEX on the radio itself**: the web app first; "the radio later if the budget allows". `docs/coverage.md:34`. Back: RAM and flash budget.
- **FreeDATA adapter, Winlink B2F and a gateway of ours** (after our own ARQ): "later, each the owner's call". `docs/arq-design.md:109`. Back: the owner's word.

## App

- **SOTA spots**: left out, 3 Dec 2026 15:29 UTC, `STATUS.md:77` (the owner: "Yeah leave sota out"). `docs/coverage.md`, `docs/roadmap.md` (item 86), `docs/next-jobs.md` and `docs/app-design.md` say so since the docs sweep of 21 Dec 2026 (`docs/reports/docs-sweep.md`). Back: the owner's word.
- **Flight and boat tracking** (AIS boats, ACARS aircraft, or internet feeds): at a later date, the owner, 29 Nov 2026, `docs/roadmap.md:145` (item 85), `docs/coverage.md:88`. Back: the owner's word; the VHF path passing 9600 baud to check.
- **TCI server for SDR programs**: later, "not on the route to done". `docs/app-design.md:44`, `docs/coverage.md:78`. Back: after the route to done, or a user asking.
- **Propagation, solar data and NCDXF beacons**: status "not planned". `docs/coverage.md:63`. Back: the owner's word.
- **Transverter offsets**: coverage says "not planned" (`docs/coverage.md:73`); the settings app's question 5 recommends dropping them (`docs/settings-app.md:186`); `development/hidden-settings.md:50` says transverter factor is now a row after all. Not settled which stands.
- **Mac and iPhone apps**: last priority, no build or signing spending until the owner raises them (the owner, 4 Dec 2026 about 02:59 UTC), `STATUS.md:81`. iOS uses the LAN page meanwhile (`docs/roadmap.md:98`, item 52). Back: the owner's word.
- **The Tauri desktop app** in place of the web app: "web app is fine for now" (4 Dec 2026), the app window liked 5 Dec; `STATUS.md:81`, design `docs/app-design.md`. Back: when the web app's gaps need native code (serial, Bluetooth, audio). Whether it is scheduled: not known.
- **Compressed audio (Opus) for internet remote**: later, `docs/link-plan.md:8`. Back: internet remote starts (parked, above).
- **Left out of the first beta, for later betas**: updates by cable from the web app, Bluetooth control and the phone, JS8, APRS and FreeDV, the LAN, data modes, the rest of `docs/coverage.md`. `docs/release-1-roadmap.md:51`. Back: after the first beta's rows pass.
