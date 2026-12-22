# remote-key: a full remote may press the radio's keys (21 Dec 2026)

Briefs: `~/.local/state/openpmr/briefs/remote-key.md`, then `remote-key-2.md` (the review of #269, `~/.local/state/openpmr/reviews/review-269.md`, rank 3 points). Branch `remote-key`, stacked on `pair-prompt` (#246), not on master.

## Where the brief and the code differ
- The first brief says to start from origin/master. On master the firmware can't tell a remote session from the computer's own app: there is no REMOTE message and no role check. Both are on `pair-prompt` (#246): REMOTE (0xCD) marks a session remote, `oppair_allows` (`firmware/opctl/oppair.c:89`) gives the role, `opctl_gate` answers ERROR 16. So this branch starts from `origin/pair-prompt`, and its pull request targets `pair-prompt`.
- On `pair-prompt` the code already allows KEY to a full session and its page already refuses an edit of the low-voltage cutoff rows made by a remote session's keys (`opctl_page_refuses`).

## How a remote is told apart
The app sends REMOTE with the device's id for a client it relays (protocol §2 6). The radio takes the app's word until the hub signs it: a modified app could leave REMOTE out. Not changed here.

## What the app does today (`remote-lan` at 6fb250f4, committed 21 Dec 2026 22:47 UTC)
- `REMOTE_KEY_FOR_FULL = false` (`app/src/hub.rs:264`): the hub refuses KEY to every remote, guest and full (`:293`). So no remote's KEY reaches the radio today, and nothing on this branch is reached from the LAN yet.
- No file in `app/src` sends REMOTE: `hub.rs:69` names it, `:290` refuses a remote's own REMOTE and PAIR, `remote_tests.rs:261` checks that refusal. The radio never learns a LAN session is remote (the review's points 1 and 2), so KEY for a full remote waits on the hub giving each remote its own radio session with REMOTE sent first. That is app work, not done here.

## What is refused, and where (firmware)
- Power key: no KEY id maps to it (`key_code`, `pmr171_oproto_glue.c:633-644`); it is its own GPIO input. No link can press it.
- Low-voltage cutoff rows (0x1008, 0x4000 + 387): SET_VALUE, SET_STEP and SET_TEXT from any remote session get ERROR 16 (`opctl_does`, on `pair-prompt`). An edit made on the radio's page by a remote session's keys is refused there, and that KEY is answered ERROR 16 instead of KEY_DONE (c68bbe0f).
- CAT 0x0C switches the radio off and is left as it is (from `pair-prompt`'s report, not re-checked here).

## Review points fixed (commit 4250838d)
- Point 4, the refusal on the wrong KEY: a refusal is now pinned on the KEY whose key acts at that moment, by port and seq (`page_refuses`, glue:743; `lk_refused_seq`, `lk_port`), and `keydone_flush` (glue:657) answers ERROR 16 only to that KEY. When a KEY comes before the last one's KEY_DONE and that last one's key has yet to act (glue:874), the last one is answered as it stands (protocol, KEY_DONE row) and a refusal that comes before the link's keys are spent (`link_idle`, glue:730) is pinned on neither KEY: the later KEY gets KEY_DONE as it stands. The row itself stays refused either way; only the answer can't say which KEY it was.
- Point 5, a radio key clearing the remote flag early: `panel_pressed` (glue:755) hands the page back at once only when nothing of the remote's is left to act (no key down, no turn, no KEY waiting, no early answer); otherwise it waits until `link_idle` (glue:730). A new remote KEY cancels the wait.
- Point 6, the 3 s notice: `page_set` (`pmr171_uiapps_glue.c:1135`) calls `Pmr171Oproto_PageChanged` (glue:765) after a change it made; with the remote flag set and the item a TX-protection row (`opctl_txprot_row`), the same notice a SET_* raises shows, with the row and the client of the port in control. Not covered: TX-protection changes keyed outside the page (the uikeys SET rows, `uikeys.c:150`, and the TX lock toggle, `pmr171_uikeys_glue.c:976`), which don't go through `page_set`. Left for the next job.
- Point 7, the `PMR171_CAT` guard: no change needed. `pmr171_oproto_glue.c` and `pmr171_uiapps_glue.c` are both compiled only inside the Makefile's `-DPMR171_CAT` block (`uhsdr/mchf-eclipse/Makefile:224` to `:317`, the files at `:255` and `:265`), so every build that has the link defines it.
- Point 8: this report and #269's tests line.

## Commits
- c68bbe0f: glue (`lk_refused`, `page_refuses`), `firmware/Makefile` cuts `page_refuses` into the glue test, 9 checks in `test_linkkeys_glue.c`.
- 42c60bf2: `docs/protocol.md` §2 6 and the KEY row.
- 4250838d: review points 4, 5 and 6; the Makefile also cuts `link_idle` and `panel_pressed` into the test; 10 new checks (a refusal after an early answer pinned on neither KEY; a refusal before the next KEY kept with its own KEY; a radio key during a remote's hold; a radio key with nothing left to act).

## Tests (`make -s build/test_linkkeys_glue build/test_opctl` in `firmware/`, under nice)
- On c89c69a6 (before): both built and passed (`test_linkkeys_glue.c: ok`, `opctl: ok`), the first time the remote-key checks were compiled.
- On 4250838d (after): both built and passed, with the 10 new checks. The new checks use `panel_pressed` and `link_idle`, which c89c69a6 lacks, so they were not run against the old code: that they fail there is not shown.
- Firmware build not run: a merge check was running when 4250838d was committed (`pgrep -f '[t]ools/merge-check.sh'`). Glue changes outside the cut functions (`Pmr171Oproto_PageChanged`, `page_set`) compile only there.

## Next
1. The coordinator's build queue: `tools/build-uhsdr.sh firmware-pmr171` on 4250838d or later (also checks `Pmr171Oproto_PageChanged` and `page_set` compile).
2. The notice for TX-protection changes keyed outside the page (uikeys SET rows, the TX lock toggle).
3. App: each remote its own radio session with REMOTE sent first; only then `REMOTE_KEY_FOR_FULL = true`.

## RELAY: the radio checks each relayed LAN remote's message itself (remote-relay, 21 Dec 2026)
- dd27ebbf (firmware), 6fc43133 (protocol row 0xCE, the KEY row, §2 6). RELAY 0xCE: u8 slot, u32 id_low, u32 id_high, u8 type, then the inner payload. Header 10 bytes, so the inner payload is at most 1014 (`OPROTO_RELAY_INNER_MAX`) and RELAY fits the 1024-byte payload and the decoder's 1032-byte frame buffer. Inner payloads that can exceed 1014: LOG_ADD and others that run to the payload's end; AUDIO is 963 (480 samples), UPDATE_CHUNK 1000 (refused to remotes). The hub must refuse a remote's frame over 1014 (not built yet).
- Link (`oproto.c`): `link_relay` (:1596) refuses HELLO, BYE, PING, CONTROL, PAIR, REMOTE and RELAY inside (ERROR 16 about RELAY, detail the inner type), decodes the inner message, marks it (`m.relay`: slot and id) and runs it through `link_deliver` (:1571), the checks every message passes (control, KEY_SET, the PTT keep-alive). A relayed KEY_SET gets ERROR 15 (:1579), as on a LAN link: my addition, the same rule.
- Role (`opctl.c:426`): `opctl_relay_begin` makes the session the remote the radio's own list holds in that slot, with its role, only when that slot holds that id and isn't expired; else false and nothing changes. Refused too: pairing off, or a session already marked remote. `opctl_relay_end` puts it back.
- Glue (`pmr171_oproto_glue.c:1018`): `on_msg` wraps `run_msg` (:1027, the old body) in begin and end, so `opctl_gate`, `oppair_allows` and `keys_remote` (hence `lk_remote` and the cutoff-row refusal in `page_set`) see the remote for that message only; a slot that fails is ERROR 16 about the inner type. A held message keeps its `relay` mark. A frame from the local app (no RELAY) runs as before.
- Defaults I chose: the device id beside the slot (the design had the slot only), so a stale slot in the hub can't run as another device's record. Answers go unwrapped by RELAY's sequence, as the design says; I read the brief's "answer through RELAY" as that.
- Tests (on 6fc43133, `make -s` then each binary, under nice): test_oproto 0 failed, test_opctl ok, test_linkkeys_glue ok. New: `t_relay` (test_oproto.c: KEY marked with slot and id, a plain KEY not marked, the seven refused inner types, KEY_SET 15, a short inner, a radio's type 8, listen-only 4, slot 8, a cut header, 1014 fits, 1015 not framed, a 1025-byte RELAY dropped) and `relay_case` (test_opctl.c: a full slot's KEY allowed and cutoff-row SET refused, the power-off path and the page refusal, a guest's KEY refused, an empty, another's, wrong-id, past-the-list, expired and revoked slot refused, a remote session and pairing off refused, the local message after as today).
- Not run: the firmware build, so the glue change has not been compiled. Next: the coordinator's build queue runs `tools/build-uhsdr.sh` on 6fc43133 (its arguments as `docs/working.md` gives them; not checked here). Then the app part (remote-lan report, RELAY section).

## remote-key-3: the RELAY review's findings, radio side (21 Dec 2026)
Review: `~/.local/state/openpmr/reviews/review-relay.md` (on ee72edf9). Fixes in 2eea8965, docs in the commit after it.
- R2-1, a revoked or expired remote kept TX on. `oproto.c` `link_deliver`: a relayed PTT no longer touches the keep-alive; new `oproto_link_keepalive`, which the glue's `on_msg` calls only after `opctl_relay_begin` passes. `opctl.c` `ptt()` records the keying remote (`key_slot`, `key_role`, `key_id_*`; `opctl_relay_begin` now sets the session's id for the message and `opctl_relay_end` restores it); `opctl_poll` unkeys (PTT_STATE off, reason 2) once that slot no longer holds that id with that role, whether or not the session is marked remote. The app's own key-up is untouched. Any paired slot's relayed PTT on still counts as the keep-alive, as the review proposed: the keying remote's revoke ends it anyway.
- R2-2, a local KEY cleared the remote mark. Glue `key_msg`: `lk_remote = keys_remote(P) || (lk_remote && !link_idle())`, the review's fix.
- R2-3, an expired slot accepted while the clock is unset. `oppair_find` refuses a record with an expiry while `now_s` is 0. I chose refusing over counting from power-on: power-on time says nothing about how long ago the record was made or how long the radio was off, so counting from it would still accept an expired record. A record without an expiry is found as before.
- R3-1: TIME_SET is now `OPPAIR_DO_CLOCK`, refused to every remote session in `oppair_allows`, guest or full; local sessions as before. No owner rule says otherwise that I found.
- R3-2: fixed by the same `link_deliver` change: a relayed PTT off clears the keep-alive only through `ptt()`'s answer, after the slot check.
- Left (R3-3, R3-4, more than a line or two): one answer convention (inner type; a refused relayed PTT answered PTT_STATE, not ERROR 16); the screen's TX-protection notice naming the slot's record instead of the app's HELLO name (`chg_port`).
- Tests (`make -s` each binary in `firmware/`, under nice). With the new checks on ee72edf9's code (uncommitted): test_oproto 3 failed (one follows from the first), test_opctl 7 failed (store expiry with no clock, relay with no clock, a full remote's TIME_SET, the revoked and expired key-ups at two base times), test_linkkeys_glue 1 failed. On 2eea8965: test_oproto 0 failed, test_opctl ok, test_linkkeys_glue ok.
- Two existing checks changed with the rule they test: `test_opctl.c:414` now expects a record with an expiry refused while the clock is not known (was found); `test_linkkeys_glue.c` "a local session's keys: as today" kept its assertion, with the remote's press now spent before the local KEY (a new check before it covers the press still to act).
- Not compiled on the host: the glue's `on_msg` change (only `key_msg` and the cut functions are). The firmware build was not run (a merge check was running). Next: the coordinator's build queue runs `tools/build-uhsdr.sh firmware-pmr171` on the docs commit after 2eea8965 or later.

## remote-key-4: the re-review's rank 3s, radio side (21 Dec 2026)
Review: `~/.local/state/openpmr/reviews/review-relay-2.md` (on e5e4fb4f). Fixes in e7442b2d, this report in the commit after it.
- R3-1 and R3-3, the date the expiry reads. New `hs_wall_s` (`firmware/hop/hopsync.c:156`), set only by trusted local sources: `hs_rtc_set` (the RTC at start-up, and again after CAT 0x52 or the GPS writes it: `pmr171_cat_glue.c:573`, `pmr171_gps_glue.c:218`), TIME_SET (`hs_time_set` records it before the Hop time row's check, so it counts with the row on GPS too; not while a GPS fix is fresh) and a GPS fix (`set_clock`). A received burst and the own clock (`hs_tx_keyup`: the RTC, or 1 Jan 2026 plus run time) never set it. `Pmr171Crypt_UtcS` (crypt glue:104-108) returns `hs_wall_s`. Why: the Hop time row decides which source times the hops, not what the date is; a burst comes over the air from any transmitter, and the own clock's date is made up. I chose the fallback over a docs-only fix, so a guest with an expiry works after a restart once the RTC holds a set time. A radio whose RTC is not present (`ts.rtc_present` false) still waits for TIME_SET or a GPS fix.
- R3-2: one sentence in protocol.md §2 6 (a REMOTE-mode session looks its device up once, at REMOTE).
- R3-4: glue `key_msg` (`pmr171_oproto_glue.c:875-876`), the review's fix: the other port's KEY still to act also sets `lk_early`, so a refusal is pinned on neither KEY and the local KEY gets KEY_DONE, not the remote's ERROR 16. The remote's refused KEY still gets KEY_DONE (its row is left unchanged).
- R3-5: new PTT_STATE reason 7, `OPP_NOT_PAIRED` (`oproto.h`), sent by the revoke unkey (`opctl.c:382`); `web/oproto.js` PTT_REASONS has its text; protocol.md's reasons list and §2 6 name it. `unasked()` not added: the session is the app's, so it would also hold the app's own next PTT on, more than a line or two.
- Tests (`make -s` each binary in `firmware/`, under nice). With the new checks on e5e4fb4f's code (uncommitted): test_linkkeys_glue 2 failed (the local KEY answered ERROR 16, and not KEY_DONE); test_hopsync not compiled (`hs_wall_s` is new; its check that the own clock makes `hs_utc_valid` true shows what the old path read). On e7442b2d: test_linkkeys_glue ok, test_hopsync 60 checks 0 failed, test_opctl ok, test_oproto 0 failed.
- Changed check: `test_opctl.c:646` expects reason 7 (was 2), changed with the rule; it was not run on the old code.
- Not tested: a burst not setting the date (no host check); `Pmr171Crypt_UtcS` (not host-compiled); reason 7's text in a browser. Whether the relaying app (not in this repo) handles reason 7 is not known.
- test_hopsync needs `firmware/third_party/monocypher`, a submodule not checked out in this worktree: copied from the main checkout for the run and removed after.
- Next: the coordinator's build queue runs `tools/build-uhsdr.sh firmware-pmr171` on this report's commit or later.
