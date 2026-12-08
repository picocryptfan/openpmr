# apps-state: where each built-in app stands (8 Dec 2026, 21:45 UTC)

Read from `firmware/uiapps/uiapps.c` (`ua_apps`, 13 tiles), `apps-trace.md`, `roadmap.md` 36-50 and 77, README, and the reports' "Next" checked against the fork's `drivers/pmr171/` (fork `pmr171` at 09f524e1). Only the Settings app is *seen working on the radio* (README "What works", 8 Dec). Every other row is host-tested or in the build and not seen. Which image is on the radio now is not known from these files (the STATUS.md line names a merged build; a device read would settle it). Size: S small, M medium, L large. Reach: how a user gets there.

State: NB not built; HT built and host-tested; IMG in the build, not seen on the radio; SEEN seen working.

| App or item | State | Reach | Files | Left | Size | Waits on |
|---|---|---|---|---|---|---|
| Settings (SET) | SEEN | tile, or hold knob/MENU | `firmware/uiapps`, `firmware/settings`, `pmr171_uiapps_glue.c` | Crypt and hopping rows still UHSDR's menu; item 48 rest (`settings-trace-2`) | S-M | - |
| ABOUT | IMG | tile | `pmr171_about_glue.c`, `docs/reports/app-about.md` | Owner checks (app-about "Next" 2) | S | owner at radio |
| GPS (stock DIR, item 39) | IMG | tile | `firmware/gps`, `pmr171_gps_glue.c`, `app-gps.md` | Bank 1 room, device check; DIR's attitude part: not known built | S | whether a GPS module is fitted (not known) |
| HFSS (stock FHSS, 42) | IMG | tile | `firmware/hop`, `pmr171_hop_glue.c`, `app-hfss.md`, `hop-crypt-design.md` | Memories as hop set and TX hops refused; stock sync caller untraced (`apps-trace` Next) | M | hop-sync trace; TX on air |
| KEYS (43, encryption) | IMG | tile | `firmware/keys*`, `crypt*`, `pmr171_keys_glue.c` | On-air cipher use between two radios not shown | M | second radio |
| VSWR | IMG | tile | `firmware/swrsweep`, `pmr171_swrsweep_glue.c`, `swr-ui.md` | Rerun checks and build (swr-ui "Next"); compare with mockup | S | TX key-up (owner) |
| APRS | IMG, receive only | tile | `firmware/aprsapp`, `pmr171_aprs_glue.c`, `app-aprs.md` | Mic-E, objects, weather; TX beacon is not in the tile | M | owner at radio |
| FT8 | IMG | tile (sets mode FT8) | `firmware/ft8`, `pmr171_ft8_glue.c`, `app-ft8.md` | Device run; CQ is TX | S | owner (TX) |
| TEXT (36-38) | IMG (screen); HT (queue, presets, ITA2) | tile | `firmware/cwtext`, `pmr171_cwtext_glue.c`, `cw-text.md` | `cw-text` Next says keyer glue is still to do; whether it is wired is not checked here; USB keyboard glue | M | keyer glue lane |
| LINKS | IMG | tile | `pmr171_usb_glue.h`, `bt_glue`, `uiapps` | Bluetooth control path review and device rows (`bt-link.md` Next) | M | owner at radio |
| A-CALL (37) | in progress | tile shows "not built" | beside this job | - | - | - |
| MUSIC (40) | NB as an app; BT route in glue (`Pmr171Audio_Music`) | tile is a stub | `btmod`, `pmr171_bt_glue.c`, `bt-modes.md` | MUSIC screen, close sends pause/disconnect, volume row exists; sound files, recorder: nothing | M (BT), L (files) | Bluetooth device run; storage |
| DMR | NB | tile is a stub | none | Name the stock module's bus; no code | L | hardware unknown: module on PI9, bus unknown |
| NETWORK / LAN (46) | NB | none | no `firmware/` dir | LAN8720 bring-up, LwIP, serve web app | L | PHY and pin bring-up; owner |
| MESSAGE, Q-CHAT, LoRa, ALE (44) | not in the image | removed from the grid | - | Nothing to port | - | - |
| RADIO: FM broadcast (41) | HT, glue in fork (`b7cb1fdb`) | three Settings rows ("Broadcast FM", station, volume); no tile | `firmware/fmchip`, `pmr171_fm_glue.c`, `broadcast-fm.md`, `fm-fixes.md` | Rows not saved (ids 513-522 over config store's 511 limit); no seek/preset screen; device run | S-M | the id limit; owner at radio |
| Scanning (47) | HT; fork glue in build | long press of the arrow keys | `firmware/scan`, `memmap`, `pmr171_chanui_glue.c`, `scan-fix.md` | Threshold fix needs an ARM build and device rows; repeater directory import not done | S + M | owner at radio |
| Backup to USB stick (49) | Channel backup and restore: IMG; stick part: not known | web app | `chanstore`, `channels-proto.md` | Stick path | M | USB host (not checked) |
| VOX, power (50) | VOX HT, glue in fork | Settings | `firmware/vox`, `pmr171_vox_glue.c`, `vox-fixes.md` | Device run needs TX; auto-sleep: not known | S | owner (TX) |
| SPI flash PG3 (77) | HT; fork glue | none (runner) | `firmware/norflash`, `pmr171_nor_glue.c`, `nor-flash.md` | Flash build, `nor-read` with owner's OK, then layout; file area is the next job | S, then M | owner's OK |
| Bluetooth module (45) | IMG | Links | `btmod`, `bt-link.md` | Review, device rows; phones first (owner, 8 Dec) | M | owner at radio |

## Order for the next app jobs
1. One device pass over what is already built (ABOUT, GPS, HFSS, TEXT, APRS, VSWR, FM rows, scan). S each; most value, since nothing but Settings is seen and later jobs build on it.
2. Broadcast FM tile with saved station and presets (S-M): a stock app, nearly done; needs the coordinator's id-limit decision.
3. A-CALL finish and the keyer glue for item 37 (M): the stock app, joined to the keyer glue.
4. MUSIC tile on the existing Bluetooth glue (M): a stock app; phone-first matches the owner's goal.
5. SPI flash `nor-read`, then a file area (S, M): unlocks logbook, recordings, backups, voice clips.
6. Scan: repeater directory import (M): done through the web app, aids "100% from a phone or laptop".
7. NETWORK over the LAN (L): the laptop path with no cable; large, bring-up unknown.
8. DMR (L): stays last until its bus is named (hardware unknown).
