# Report: app-rigctld (21 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/app-rigctld.md`. Branch `app-rigctld`, from master `a299ea5f`. No radio used.

## Done

- `f3029abe` App: `app/src/rigctld.rs`, a rigctld-protocol server on 127.0.0.1 (port 4532 by default), off by default; `web/rigctl.js` answers its link requests through the page's own Session, control and PTT; the setting in Settings, This app; `link.js` keeps the latest METERS and gains `off()`; `app.js` exposes `window.pmrRig`.
- `2d87e52d` Two failing tests fixed (brief app-rigctld-2): `extended_replies_and_unmapped_commands` expected the old frequency after `+F 7074000`, which the fake keeps (test wrong). `rigctl -m 2` hung on `M PKTUSB 0`: Hamlib 4.7.2's `rig_set_mode` first sends `\get_lock_mode`, and `netrigctl_get_lock_mode` reads a value line and then one more line (netrigctl.c 2794-2811); rigctld answers `0` then `RPRT 0` (rigctl_parse.c 5857-5887, no ARG_OUT at 384). The server answered `RPRT -11`, so rigctl waited for a second line until killed (server wrong; seen in a `rigctl -vvvvv` trace). The server now answers `\get_lock_mode` as rigctld does. The test's expectations also changed, from that run: `i` prints 0 while split is off (Hamlib answers it itself, rig.c `rig_get_split_freq`), and RFPOWER prints `0.4`.
- Same commit: a port already in use now gives "Port N on 127.0.0.1 is already in use by another program (another rigctld?): choose another port." (`start_error`), tested on a port held by the test. Tests use port 0 (a free port); none uses 4532.
- Docs: `docs/rigctld.md` (setting up WSJT-X, JS8Call, fldigi and others; what is mapped).

## Design

- The page holds the radio's link (link.js over the serial bridge), so the Rust server parses Hamlib's text and asks the page for six link operations (state, set_state, meters, ptt, get_setting, set_setting) over a Tauri channel; the page answers with `rigctld_reply`. The mapping, error codes and PTT ownership live in Rust and are tested there on a fake link.
- PTT: `T 1` calls app.js's `pressPtt` (needs control, the same PTT keep-alive, so the radio's TX gate and protections apply), then waits up to 1 s for PTT_STATE: on gives RPRT 0, a refusal RPRT -9, no answer releases the key and gives RPRT -5. The client that keyed is recorded; when it disconnects, or the server stops, the radio is unkeyed. If the page itself stops, the radio's own 1 s PTT timeout unkeys it.
- `\dump_state` follows rigctld's protocol 1 as Hamlib 4.7.2's `rigctld -m 1` prints it and `netrigctl_open` reads it (checked against `~/Work/hamlib` at 814b01163).

## Mapped and not

Mapped: frequency, mode and passband (LSB, USB, CW, AM, FM, PKTLSB, PKTUSB), VFO read (set only to the VFO in use), PTT, split read, split TX frequency (only while split is on), RFPOWER (power step / 25), STRENGTH, SWR, RFPOWER_METER_WATTS, the TUNER function (settings row 566 "Antenna tuner").
Not available (RPRT -11): split on or off and changing VFO (no link field), split mode, CWR (CW is its own mode), RFPOWER_METER (no full-scale watts on the link), SWR while receiving, every other level, function and command.

## Defaults chosen

- Port 4532, bound to 127.0.0.1 only; off until ticked; kept in localStorage.
- Ranges in `\dump_state`: 0 to 4294967295 Hz (the link's u32) for RX and TX, so Hamlib restricts nothing and the radio's TX range and TX lock decide.
- STRENGTH: S9 = -73 dBm below 30 MHz, -93 dBm above (IARU Region 1).
- METERS older than 2 s count as none. Page answer wait 1.5 s; `timeout=1500` in `\dump_state`.
- Errors: no link EIO (-6), no control or refused ERJCTED (-9), timeout ETIMEOUT (-5), radio ERROR 3 EINVAL (-1), 4, 7 and 9 ERJCTED, 1, 14 and 15 ENAVAIL, others EPROTO (-8).

## Dependencies

- `serde_json = "1"` as a dev-dependency (tests only); it was already in Cargo.lock through tauri.

## Tests

- Web: `node --test web/test/rigctl.test.js web/test/cw.test.js`: 9 pass, 0 fail (on f3029abe's tree, before commit).
- Rust, coordinator's run on 22c16f5b: 20 passed, 2 failed (the two above).
- Rust, on 2d87e52d: `cargo test --no-fail-fast rigctld::tests::` (a merge check was running, so only the rigctld tests): 17 passed, 0 failed, 6 filtered out; Hamlib 4.7.2's `rigctl -m 2` test included (rigctl installed).

## Review fixes (brief app-rigctld-2; review of #220 at 1065d35b)

Code `d3a98ea6`, doc `3dab3876`. Each new test fails or does not build on 1065d35b (by reading; not run there).
- 1 (high) fixed: the parser takes the name and arguments with `split_once` and `chars()`, never a byte index, so `+`, `\ éé` and any bytes are answered. A `ClientGuard` whose `Drop` closes the connection and unkeys runs on every end of a client's thread, a panic included; a lock a panicked thread held is taken back. Tests `lines_that_panicked_the_parser_are_answered`, `a_client_thread_that_panics_unkeys_and_closes` (the fake link panics on STATE).
- 2 (high) fixed: a key-up with no answer in time, or a failed page, gets an unkey at once; ids and the waiting calls are process-wide, so ids never repeat across servers and an answer reaches its call while its server stops; `rigctld_reply` returns true for an `on: true` nobody waits for, and `web/rigctl.js` unkeys on it; `Server::stop` unkeys while a key-up is in flight. Tests `a_key_up_with_no_answer_is_unkeyed`, `a_late_key_up_answer_asks_the_page_to_unkey_and_ids_never_repeat`.
- 3 (high) fixed: a line holding ` HTTP/` or shaped as a `Name: value` header closes the connection before it runs. Test `a_web_request_is_closed_before_any_command_runs` (a text/plain POST with `T 1` and `F` in its body, and a bare `Origin:` line). Whether a browser sends such a request at all stays not known; this holds either way.
- 4 (medium) fixed: a client's key-up ends 60 s after it was made (`KEY_LIMIT`, the radio's longest TX timer setting), through a read time-out while the client holds PTT, so a quiet or frozen client is unkeyed too. Test `a_key_up_ends_at_the_key_limit_while_the_client_is_quiet` (a 300 ms limit). No time-out for a client that holds nothing: it has nothing to let go, and Hamlib clients don't reconnect after a close.
- 5 (medium) fixed: one rule: leaving the page (blur, hidden) ends only the page's own PTT; a program's key-up goes on in the background and ends at its unkey, its disconnect, 60 s or the server stopping. The footer and `docs/rigctld.md` say so. Not known: whether a minimised webview slows the 250 ms keep-alive enough for the radio's 1 s watchdog to drop a key-up; a run on the radio would settle it.
- 6 (low) part fixed: a `T 1` while another client holds PTT is rejected (`RPRT -9`; test `a_second_client_cannot_take_a_key_up`). Left: a client's `T 1` while the app's own button is on the air still takes the slot, and any `T 0` unkeys: an unkey is always carried out, by choice.
- 7 (low) fixed: answers no longer go through `state.run`, so stop's unkey is answered; stopping and starting run in `spawn_blocking`, off the async threads.
- 8 (low) fixed: at most 16 clients (`MAX_CLIENTS`); more are closed as they connect.
- 9 (low) fixed: `docs/rigctld.md` gains "Who can reach it" (127.0.0.1 only, no password, as Hamlib's rigctld).
- Defaults chosen: `KEY_LIMIT` 60 s (replaced below by `KEY_QUIET`), `MAX_CLIENTS` 16.
- Web on d3a98ea6: `node --test web/test/`: 337 pass, 0 fail. Rust: see Next.

## Quiet time (brief app-rigctld-3)

Code `71c47533`, doc `8a539d23`. The 60 s cap cut WSPR (about 110 s) and FST4W with the radio's TX timer off; the app now adds no time limit of its own.
- A key-up ends at the holder's unkey, its connection closing (as before), the server stopping, or the holder sending nothing for `KEY_QUIET` = 120 s: any byte from it, a part line too, starts the quiet time again (`Shared::heard`). With the radio's TX timer on, the radio ends the key-up as any PTT.
- Sources for 120 s: WSJT-X and JS8Call poll a Hamlib rig on a timer that keeps running while keyed (`PollingTransceiver.cpp`: the timer stops only at shutdown or interval 0), and each poll asks at least `get_ptt` when PTT is by CAT (JS8Call's `HamlibTransceiver::poll`; WSJT-X's not read). Their poll interval spin box (`Configuration.ui`, `CAT_poll_interval_spin_box`) sets a minimum of 1 s and no maximum, so Qt's QSpinBox default of 99 s holds: 120 s is above it. Read in JS8Call's copy at `firmware/third_party/js8call` and in a WSJT-X source mirror.
- fldigi: `hamlib_set_ptt` sets `hamlib_bypass` while keyed, and its poll loop skips everything while that is set (fldigi `src/rigcontrol/hamlib.cxx`, master). So fldigi sends nothing during a key-up, and an fldigi transmission through the server longer than 120 s is cut. No quiet time fixes that and keeps the review's medium 4; the owner's or coordinator's call. `docs/rigctld.md` says so.
- Tests: `a_key_up_lasts_while_the_program_keeps_talking` (0.5 s quiet time, polls every 0.1 s for 1.1 s, then quiet: unkeyed); `a_quiet_program_is_unkeyed` (the old 300 ms test, renamed).
- Web on 8a539d23: `node --test web/test/`: 337 pass, 0 fail (web/app.js comment and the footer in web/index.html changed).

## Quiet time setting (brief app-rigctld-4)

Code `7517b356`, doc `496dedb6`. The owner's "Yes" (21 Dec 2026): the quiet time is a setting, 2 min by default.
- Where: Settings, This app, Other programs (Hamlib), "Unkey a quiet program after": `web/index.html` `rigctld-quiet` (select and help line after the port), kept with the other two in localStorage by `web/rigctl.js` (`QUIET`, `load`, `setup`). Choices 2 min (default), 5, 10, 30 min, Off; a stored value not offered reads as 2 min.
- Server: `rigctld_start` takes `quiet` (seconds, 0 Off, none = `KEY_QUIET`, `quiet_setting`); `rigctld_quiet` sets a running server's (`Server::set_quiet`) without a restart, which would drop every program and end a key-up on the air. Off: `key_left` is None, so `serve` waits on the client with no timeout; the key-up ends at the unkey, the disconnect (`ClientGuard`) or `Server::stop`, the radio's TX timer the only time limit.
- A change applies from the next key-up: a key-up keeps the quiet time it started with (`Shared::until` holds it), so a program on the air isn't cut short, or kept on, by a change it didn't know of.
- Tests (fake clock, `Shared::with_clock`): `the_quiet_time_is_2_min_by_default`, `each_quiet_time_is_honoured`, `off_never_unkeys_a_quiet_program_while_it_stays_connected`, `a_disconnect_still_unkeys_with_the_quiet_time_off` (real server), `a_new_quiet_time_applies_from_the_next_key_up`. On the old code they don't build (`with_clock`, `quiet_setting`, `set_quiet` are new). Web: two new tests and the load test's new field fail on e962b778's `rigctl.js` (3 failed, 4 passed).
- Web on 7517b356: `node --test web/test/`: 339 pass, 0 fail. Cargo on 7517b356: not run: a merge check (worktree check-221) still ran at 16:31 UTC, past this job's call budget, so the run waiting on it was stopped before it started cargo; left to the coordinator: `cd app && ../tools/capped.sh 8G timeout 2400 nice cargo test --offline --no-fail-fast`.

## Holder race (brief app-hub-2; Aram's finding 3 on #250, also here)
- bef8f544: the holder check and the claim are one step under the `ptt` lock, before the link call of up to 1 s; a
  failed key-up undoes the claim; an unkey during the call wins (the answered key-up is unkeyed again). `Server::stop`
  and the accept loop use the poison-safe `lock()`.
- Each new test on the code before its fix (the fix taken out for that run only): `two_clients_keying_at_once_cannot_both_hold` and `an_unkey_during_a_key_up_call_wins` failed; `a_refused_key_up_leaves_nobody_holding` passed (it guards the new claim's undo, not an old bug).
- Cargo on bef8f544, `cargo test --offline --no-fail-fast`: 39 passed, 0 failed.

## Next

- #220 stays a draft. Owed: the radio rows above; a check with fldigi of a transmission past 2 min with the setting at 5 min and at Off (not run: no radio in this job).
