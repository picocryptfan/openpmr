# watts-join: all of power in watts in one branch (25 Dec 2026)

Branch `watts`, from `watts-about` (7da7f057e). No radio, no key-up, no firmware build, no pull request.

## For the TX reviewer: what each part brings
| Part | Changes the drive | Its report |
|---|---|---|
| `watts-table`, `watts-power`, `watts-fix` | yes: watts to a drive position, the 20 W hold, the watt protection as a cap | their own |
| `watts-screen`, `watts-about` | yes, in the places listed under "What changes the drive" | `watts-screen.md` |
| `watts-app` (1040f8f79) | what the app, a program and a channel can set | `watts-app.md` |
| `batch-11` (57f44ec8d, #421) | its own pull requests | #421 |
| `voice-limiter` (604bcb26a) | the peaks of the sound, not the drive | `voice-limiter.md` |
| This job's own code (14c7cbb18, bd4daf159) | no: words, one flag, and what the page's box does | here |

## Where they meet
1. **`tx_factor`** (`pmr171_eepromcal_glue.c`) turns the watts or the step into `ts.tx_power_factor`. It takes the lower of the figure, the 20 W hold and the watt protection. The limiter doesn't read it, and it doesn't read the limiter.
2. **The limiter's ceiling** (`tx_voice_ceiling`, 1.037, `tx_processor.c`) is in units of that drive. Nothing sets the variable, so it is 1.037 everywhere. The watts table counts SSB and digital at 1.037 of CW's drive (`level[]`, `wattstab.c`), so for SSB voice, USB sound and FreeDV the figure set and the peak allowed are the same amplitude.
3. **Where they are not the same**, as drive, not watts on the air:
   - AM: the table counts 0.976, the limiter lets 1.037 by, so a peak can have 13 % more drive power than the figure counts.
   - Our own FT8, FT4, JS8, SSTV and Olivia: the ceiling is 1.25, and the code's own note says they peak at 1.17 at most. Against 1.037 that is 27 % more drive power.
   - RTTY and PSK aren't limited; the last hard cut is 1.6.
4. **The key-up order**, as read in `radio_management.c` and `audio_driver.c`: `RadioManagement_SetPowerLevel` works the factor out; then the codec switches; then `Pmr171TxSwitch_Run` with the drive ops and `Pmr171TxProtect_DriveOn`; then the mute times are set and `ts.txrx_mode` becomes TX. The first audio block after that runs `TxProcessor_PrepareRun`, which clears the limiter and what the last over left. So the factor is in place before the drive, and the sound starts from rest.

## The merges
- `watts-app` (f89cc677d): one conflict, `firmware/Makefile`, both function lists kept.
- `batch-11` (85054aaab): two. The manual's Power section: the watts text kept, "test.14" and the line on peaks taken. `test_fmapp.c`: 1016 first unused, both notes. Settings ids 1013 (Hold TUNE), 1014 and 1015 don't clash. #421 was not in `master` when this was written.
- `voice-limiter` (4c1a25323): none. The three stand-ins given twice in `tools/panelsim/main/stubs.c` came from `batch-11`, not from here; one copy is left.

## What this job added
1. **"About" by power range** (14c7cbb18). `gen_table.py` writes a flag beside each row from the sets that have readings on it. Range 0's 60, 30, 15, 12 and 10 m now say "about" on the main screen, the Power panel, Settings, the channel editor and the app. Range 1's 60 m was read at 12.0 V only: it counts as read at either supply. No position in the table changed.
2. **One case the brief didn't name**: on a band where the user filled in their own power table, the watts are their readings, so inside the band it says "5W".
3. **"About" in STATE** (bd4daf159): flag bit 6, `OPROTO_STATE_ABOUT`, from `Pmr171EepromCal_PwrRead()`, set only with watts known. It alone pushes no STATE. Neither the brief nor `codes.md` names a bit: 0 to 5 were taken, and no local or remote branch uses 6. **It needs a line in `codes.md`.** Rust passes the flags as sent and needed only a test.
4. **The page**: "Gives about 5 W here: a guess, not measured." and "This band gives about 14.5 W at most."
5. **The box**: a figure it can't send (over the top, under the least, or empty) is replaced by the power in use, with "Not sent: the power is 0.1 to 20 W." beside it; the same for steps. The reason goes with the next setting sent.
6. **Words** (ae77465d7): the changelog, the manual, `protocol.md`. The setting's help changed too, since "measured on the bands from 160 to 10 m" isn't true on range 0. The manual still said voice peaks may reach 1.6 times the step; it now says what the limiter does.

## Tests changed, and why
`test_pwrfloor_glue` and `test_wattstab` wanted "5W" on every band of range 0. They now want "about" on the five not read, band by band, and "5W" on the others.

## Tests, on 76cf9eaaf
- Watts, screens and link: `test_wattstab`, `test_wattset`, `test_pwrtab`, `test_pwrfloor_glue` (667,276 checks), `test_pwrcap_glue` (1,004,754), `test_pwrwords`, `test_setstate_glue`, `test_chanui`, `test_chanui_keyed`, `test_tuner`, `test_tuner_glue`, `test_uikeys`, `test_mainview`, `test_streams_glue`, `test_oproto`, `test_helloack_glue`, `test_chanrecall_glue`, `test_vfoctl_glue`, `test_memmap`: 0 failures. `test_settings` (6,446,871) and `test_fmapp` passed on the same code before it was committed.
- Sends, limiter and FreeDV: `test_voicelim` (862), `test_digsend` (1,324), `test_fmdev`, `test_txpeak`, `test_aprs_glue`, `test_aprs_glue_rx`, `test_send_glue`, `test_send_glue_fdv`, `test_fdv`, `test_fdv700`, `test_fdvframe` (226), `test_cwkeep`, `test_vox_glue`: 0 failures.
- Web: 868 passed, 0 failed. `pmr171/tests/test_oproto.py`: 28 passed; the rest of the Python tests were not run.
- `armsyn.sh` over all 750 files: 0 errors.
- Each of this job's 14 rules undone alone in a copy: 14 caught (built, ran, exit 1).
- **panelsim was not run**: a merge check was running each time. Its command: `python3 tools/panelsim/check.py`, which reads no scene names, so it runs every scene; the seven to look for are wattlow, wattmain, wattmax, wattnear, wattnearp, wattpa and wattstep.

## Not done, not known
- **Rust: the changed test has not been run.** There is no cargo `target` in this worktree and the rules allow no new one: `cd app && cargo test`.
- `test_chs2` was not run here (3.5 minutes; `watts-screen` ran it). The page was not looked at in a browser.
- A figure the radio itself refuses (over the watt protection) still stays in the box while it has the focus; the status line says why. Seen in the code, not changed.
- What voice gives in watts on the air at a figure set is not known: no reading of it exists.

## Next
The build, not queued: `fw watts test_wattset test_wattstab test_pwrfloor_glue test_pwrcap_glue test_pwrwords test_settings test_uikeys test_chanui test_chanui_keyed test_tuner_glue test_mainview test_oproto test_memmap test_helloack_glue test_streams_glue test_chanrecall_glue test_setstate_glue test_vfoctl_glue test_voicelim test_digsend test_fmdev test_aprs_glue test_txpeak test_send_glue test_send_glue_fdv test_fdvframe`
