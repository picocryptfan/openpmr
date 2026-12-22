# App: the radio's link in a hub (part 1)

Job 7 of the USB control plan (#237, `docs/reports/usb-control-plan.md` on `usb-control-plan`, section 3 and job 7).
Branch `app-hub`, stacked on `app-rigctld` (#220, a draft): its pull request is based on that branch.

## Design
- Threads: the hub (`app/src/hub.rs`) owns the serial port. One reader thread feeds the radio's bytes to the hub, one
  ticker thread calls `tick` every 50 ms (PING, the PTT lapse, old routes). Clients hand the hub whole or partial
  frames; each client has its own decoder. The hub's state sits behind one lock, and the write to the port happens under it, so
  frames reach the radio in the order the hub took them. Sinks (a Tauri channel, an in-process queue) never call back.
- The page: `NativeTransport` calls `hub_open`, `hub_write` and `hub_close` (the same arguments as `serial_*` had);
  bytes come back on the same data channel and `lost` on the events channel. The page is a `Local` client. Its
  HELLO goes to the radio as before and the hub keeps the HELLO_ACK. The demo radio stays in the page and never
  touches the hub. `serial_open`, `serial_write` and `serial_close` are gone, so nothing else owns the port.
- Sequence numbers: every client frame goes out with a hub sequence number. A reply with that number goes back to
  its client only, with the client's own number restored. Frames with no route (pushes) go to every client unchanged,
  and so do METERS, TX_STATE, SPECTRUM, PTT_STATE and every ACCESS that ends control.
- rigctld: `HubLink` (in `hub.rs`) implements rigctld's `Link` on the hub as a `Local` client: STATE_GET, STATE_SET,
  SET_GET, SET_VALUE and PTT become frames. METERS come from the hub's latest METERS with their age. A key-up waits up
  to 1 s for PTT_STATE, then repeats PTT on every 250 ms until rigctld unkeys. The page's `rigctl.js` answers are no
  longer asked; the requests channel is ignored (part 2 removes it).
- Lending: one holder, `Local` (the page and rigctld, both run by the person at the computer) or one `Remote`
  client. A remote client gets control with CONTROL only when nobody holds it. The person at the computer takes it back
  with one CONTROL, and the remote gets ACCESS listen, reason 3; if it was keyed, PTT off goes first. A remote's
  CONTROL release answers ACCESS listen, reason 5, and the hub keeps the radio's control. Any ACCESS from the radio
  that ends control (reason 6 included) clears the holder and the key, and goes to every client.
- Gate: a client without the lend may send only reads (HELLO, PING, CONTROL, STATE_GET, SUBSCRIBE, SET_GET, MENU_READ,
  MEM_GET, CHAN_INFO_GET, CHAN_READ, LOG_GET, TEXT_STATE_GET, SET_DESC, UPDATE_GET) and PTT off. Anything else gets
  ERROR 4 (listen-only) from the hub and never reaches the radio. The role hook `Policy` runs first on every
  non-read frame; `allow_all` passes everything today, and job 9 fills it in (guests, and power-off from any remote,
  stock CAT 0x0C included).
- PTT: the holder's PTT on repeats pass through as they come. The hub sends PTT off at once when the keyed client
  goes (detached, or its sink fails) and when its repeats stop for 1000 ms. It never sends PTT on of its own, and the
  radio's own 1 s keep-alive is untouched.
- Keep-alive: once a HELLO_ACK is seen, the hub sends PING every 2 s and answers the radio's PING itself. Clients'
  PINGs are answered by the hub. The page skips its own 2 s PING on the hub (`hubPings`). The radio's PONG to the hub's PING
  goes to every client, so the page still sees the drop counts.

## Done (873750ef)
- `app/src/hub.rs`: the frame codec (as oproto.js's), the hub, `HubLink` for rigctld, and `hub_open`, `hub_write`
  and `hub_close`. `main.rs` registers them in place of `serial_open`, `serial_write` and `serial_close`, which
  `serial.rs` no longer has (it keeps `serial_find`, `pump` and the USB ids). `rigctld_start` builds its server on
  `HubLink`.
- `web/link.js`: `NativeTransport` uses the hub's commands and sets `hubPings`; `Session.pttTick` sends no PING
  when it is set. The demo radio and Web Serial are unchanged.
- PTT repeats from `HubLink` and their stop share one lock, so no repeat can follow the unkey.

## Tests
- Cargo, `app/src/hub_tests.rs`, on a fake radio that keeps the radio's 1 s PTT keep-alive and 5 s idle close: the
  codec; hand-off (a remote takes control, a second remote can't, the computer takes it back and the remote's key-up
  ends at once); PTT repeats through and PTT off at exactly 1000 ms after the last; a client detached or failing
  while keyed is unkeyed at once; reason 6 ends every client's control; the hub's PING keeps the session open for
  12 s; replies go to their own client; the role hook refuses before the radio sees a frame; rigctld over TCP through
  `HubLink` keys with repeats past 1.6 s, and nothing goes out after its unkey. Not compiled or run yet: see Runs.
- Node: `web/test/hub-page.test.js` (3 tests: no page PING on the hub, the page's PING elsewhere, the hub's commands).
  `native-transport.test.js` now expects the hub's commands in place of `serial_*`; its assertions are otherwise the same.
- Runs on 873750ef: `node --test web/test/` 342 tests, 340 passed, 2 failed (the demo Keys page,
  `demo-caps.test.js`, and the 1000-channel read, `stockbackup.test.js`). Both passed when run again alone, here and
  on the base commit's files, with the load average at 19 during a merge check.
- Cargo: not run by this job on 873750ef (a merge check ran past its calls); first run by brief app-hub-2, below.

## Part 2
1. The remote server (job 8): TLS WebSocket clients attached as `Role::Remote`; pairing and roles fill `Policy`
   (job 9: guests, power-off from any remote, stock CAT 0x0C included).
2. The person's one-click take-back in the page: a button that sends CONTROL when a remote holds it, and the
   holder shown (a hub event to the page; today the page only sees ACCESS).
3. Remove the page's rigctld answers (`rigctl.js` `answer`, `PageLink`, `rigctld_reply`) and the requests channel.
4. Check on a radio what sequence number the firmware gives its pushes (STATE after a knob turn, SETTING pushes):
   not known. A push whose number matches a live route goes to that route's client only.
5. A remote's CONTROL release keeps the radio's control in the hub; whether it should give it back is open.
6. The page's round trip (`rtt`, used by TIME_SET) is HELLO's only on the hub; the hub could pass its PING's.

## Radio rows through the hub (receive only, none run: no radio in this job)
The runner (`tools/usbctl/usbctl.py`, branch `usb-run`) opens the port itself, so through the hub it reaches the
radio only by the app's rigctld (`rigctl -m 2`) until job 8's remote server exists. With the app connected, rigctld on:
1. R1-R3 shape: frequency and mode read and set by `rigctl -m 2` (`f`, `F`, `m`, `M`), read back on the radio's screen.
2. R9 shape: the page's meters and spectrum stream 10 minutes while rigctld polls `l STRENGTH` each second.
3. L4 shape: the page and a rigctl client at once, 200 reads each, no answer lost or crossed.
4. L5 shape: the radio restarts in receive; the page's link drops, reconnects, and rigctld answers again.
5. L8 shape: an idle hour with no page activity; the session stays open on the hub's PING alone.
6. Then one key-up row (the owner's rules): `rigctl -m 2` `T 1` for 3 s and `T 0`, at the lowest power.

## Review fixes (brief app-hub-2; Aram's review at 1fa00a32)
- High 1 (50143506): `ptt_on` stops an earlier repeat before arming one; at most one runs, T 0 ends it.
- High 2 (50143506): each repeat goes through `Hub::repeat_ptt`, checked and sent under the hub's lock; it sends
  nothing and the thread stops once the key-up is over (PTT_STATE off, any client's unkey, control gone, hub closed
  or lost). The page's PTT 0 wins, and after a trip the repeats stop so the radio's latch can release.
- Medium (bef8f544 on app-rigctld, merged in c2b9a789): the holder check and claim are one step.
- Low: poison-safe `lock()` in rigctld (bef8f544); HubLink queues only STATE, SETTING, PTT_STATE and ERROR, at most
  64 (50143506). Left as is, with the reason in the reply on #250: the holder kept across a hub reconnect, and a
  rigctld T 1 while the page is keyed (both can only refuse or unkey, never key).
- New tests in hub_tests.rs, each run with its fix taken out: the four High 2 tests (PTT_STATE off, the page's unkey,
  control lost, the page giving control back) and `an_idle_rigctld_link_queues_no_meters` failed.
  `a_second_key_up_after_the_radio_ended_tx_leaves_one_repeat_and_t0_ends_it` passed with either High fix taken out
  alone (each one stops the old repeat); it was not run with both out, so whether it fails on 1fa00a32 is not known.
  `a_lost_hub_stops_the_repeat_thread` passed with the old repeat too.
- Cargo on 50143506, `cargo test --offline --no-fail-fast`: 55 passed, 0 failed.

## Next
Pull request #250 waits on Aram's re-review of the fixes above.
