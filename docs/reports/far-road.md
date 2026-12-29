# The direct line from away, switched off (far-road)
29 Dec 2026. The design is `docs/reports/own-road.md` on the branch `own-road`. No radio, no firmware build, no packet to the real lookup network: tests on loopback and in a sealed lab only.
## What stands
- `app/link/src/far/`: the notes and their keys (`record.rs`), what is kept on disk (`book.rs`), the lookup client (`lookup.rs`), the question to one node (`question.rs`), the wrapper in front of QUIC (`gate.rs`), QUIC with both keys pinned (`quic.rs`), the pipe into the link as it is (`pipe.rs`), one socket (`port.rs`), many ports (`many.rs`), the home's end (`home.rs`), the device's (`device.rs`) and the one-time text (`once.rs`). `app/link/src/reach.rs` chooses between the addresses at home and this road.
- **Off.** `FAR` and `MANY` are false, and a test fails if either is true. Every socket of the road needs an `Allowed`, which only `allowed()` makes, and it gives none while `FAR` is false; a test lists the places that open or connect a socket. Switched off, no file of this road is read or written. The recorder: with a device ticked for away, the home sent 0 packets in 20 s (row `off`); a stray packet sent on purpose was counted (row `stray`).
- **The wiring.** A pairing at home hands the device a secret of its own and up to 16 lookup nodes, in the session the code has just proven, and only where `near` holds. The tick "May connect from away" is kept per device and is off. Remove and "Cut them off" end the device's line, question and secret before the press returns. Sharing off ends the line and the question and keeps the secret and the tick.
- **Many ports** (`MANY`, Q223). When the device's port changes, it opens 256 sockets towards the home's one port. The home, if its own port is steady, says a word to ports of that one address: 100 a second, 3,500 and 35 s at most, one search at a time, the same address again only after 60 s. A search ends with a line, a new address, Remove, Cut them off, the tick and sharing off.
- **Round a VPN** (Q222), behind a tick at home, off. Only when the lookup nodes see the ordinary way out change its port: a second socket, held to the real network card (`near.rs`), takes over when its port is steady. The lookup library's own socket stays in the VPN. The page says for each device what came of it.
- **A line in use is over 2 s after something was sent and no packet came back,** at both ends; a silent line ends after 50 s. A call goes out again after 12 s without a word. The home hands a new line to the link only when nothing of the old one is left.
- **The device's end:** the addresses at home first, 1.5 s ahead or until they have all failed. The first computer that shows the pin gets the hello. Again by itself after 3, 5, 10, 30, then every 60 s. After five tries without a line the lookup network is asked every 5 minutes only (about 0.2 MB each); a person's Connect asks at once.
- **What it says:** when it gives up, that from here nobody can tell a computer that is off from sharing off or the tick off. The message `road` is in `tools/radio-connector/design.md`. A pairing whose secret couldn't be kept says so at both ends.

## The joined state (away-test)
Branch `away-test`: `far-road-3` (dac0bbe7c), `pair-near-2` (2fce6c1e3) and `far-road-4` (a88d60626). The joins kept both sides. The line from away comes from 127.0.0.1, which isn't near in a program, so `serve` leaves it out of the strangers' seats (`the_line_from_away_needs_no_strangers_seat`). In `home.rs` the test's own list of lines is now `stands`, beside far-road-4's count `lines`; a call by the text also names a port of the call before. After the join (934b22607), a commit each:
- **c1aed5657:** `nothing_else_opens_a_socket` lists `many.rs`'s one `.connect(`, with the reason, and checks that its socket comes from the gate.
- **6d840893c:** a try that no lookup node answered isn't one of the five. After a long stretch without a network the next try goes out at the ordinary pace, a minute at the most. Tries that count stay counted (`a_try_that_no_lookup_node_answered_does_not_count`).
- **ab81f9490:** `nothing_turns_the_rule_off` allows the one option by its whole text. It was wider than it looked: an option after an empty line in the list wasn't read. Now the whole list is, optional dependencies are counted, and the two places that ask the rule must do with the answer what they do today.
- **de827de1d:** the row `once-hotspot-gap`.

**The lab on de827de1d,** two rows at a time, no merge check beside them (load 2 to 10 on 8 CPUs): 15 of 15 rows, no stray in any. The rows `once-*` are the two ends of the real run, begun with the lookup network's names; in each line the device tuned the pretended radio, home said so, a sending was refused, the sound arrived (243 to 251 pieces in 5 s), and nothing went out in the 10 s after the end. Seconds from the device's start:

| Row | Paired | A line | Then |
|---|---|---|---|
| `once-steady-twice`, 3 times | 8.0, 11.5, 7.9 | 13.5, 18.8, 15.2 | the second device hears "used" after 0.1 to 0.2 |
| `once-steady`; `once-hotspot` | 7.8; 14.3 | 15.1; 24.1 | |
| `once-vpn-hotspot` | 9.8 | 23.1 | round the VPN |
| `once-hotspot-moves` | 18.2 | 26.0 | two new addresses: back after 12.3 and 14.9 |
| `once-hotspot-gap` | 15.8 | 29.8 | twice 20 s without a network, then a new address: back after 9.0 and 6.8 |
| `once-hotspot-again` | 9.5 | 18.9 | both programs started again, no text: 5.9 |
| `once-steady-late` | never | | told "no longer holds" after 0.1 |
| `both-open`; `hotspot-open`, twice each | | 10.4, 10.7; 9.8, 10.0 | 25 of 25 echoes back |
| `con-steady-closed` | | 5.6 | hears that the app at home was closed; back 1.5 after it opened |

**Tests on de827de1d,** four at a time: the ordinary build, the link 279 passed, 0 failed, 5 ignored, the connector 2 passed; the link with the feature 284 passed, 0 failed, 5 ignored (three tests that hold only while the road is off are left out there). The mark is in the test's two programs and not in the ordinary connector; the app's `cargo check` passes on the same code. The home's program built for the run was started for 20 s with no network but loopback: it said that it is a test build, its two options, the text and its end, never "ready", and ended within 4 s with nothing left running.
**Broken copies** (one guard taken out at a time): 11 of 12 caught by their test, the uncounted try among them (its first run ended without a test result; run again, it was caught), and a release build with the feature is refused. **Not caught, 5 runs of 5: "one device a text"**, the swap of `claimed` in `Once::pairing`. By the code it stands before anything is kept, and once a pairing is through "used" refuses as well; the test's two devices don't reach it in the short moment between the two. A test with a slow `adopt` would show it: not written.
**Still running as this was written:** `connector/tests/run.py` on the ordinary build (Next 0). It has no result on any commit of this branch.

## The one-time text: the first test from away
- **The feature** `away-test` is in the crates `link` and `connector`. The app with its window refuses to compile with it, and so does a build without debug assertions. Such a build opens only `/dev/pts/` (links are followed first). `the_test_from_away_stays_out_of_every_program` reads the workflows, `tools/` and the manifests; the Windows workflow and `build-app-portable.sh` fail on the mark in a finished program (neither was run).
- **The text:** 112 letters; version, the home's pin, a secret, the public half of an X25519 key, a checksum, and whether home searches for ports. The private half stays in memory and is wiped at the text's death: used, 15 minutes by the clock or the timer, or the program's end. A call carries the device's certificate, sealed to that key; only a certificate so named gets a line, and on that line nothing runs but the pairing. The first device that confirms has it; another hears "used", up to 5 times, a second apart. `near.rs` and the 8 digits don't know it.
- **Two searches:** after the pairing the device calls again with its own secret, the ordinary way, with Remove and Cut them off as they are.
- **The home's end:** `connector/tests/away_test.py` plays the radio and runs `openpmr-away-home`, in a folder of its own. `--round` and `--search` are off at first; `--again` lets the device of the run before call without a text. The device may listen, tune and stop. **The device's end:** the connector takes the text as `code`, with an empty `address`, and tries it for 15 minutes at the most.
- **To look at:** if the line breaks between the device's "I have it" and the home's "done", the device counts itself as paired and may need a new text.
- **Not known:** whether the connector builds on the tablet; whether `near.rs` finds this computer's real card (`--round` says so in its first seconds).

## The lab before the join
`app/link/lab/far-lab.sh`, two providers' routers between the homes, 40 lookup nodes. The computer was loaded (8 to 56 on 8 CPUs), so the seconds are worse than on a quiet one. No stray in any row. Seconds are middle and worst, or first and last.

| Row | A line | Seconds |
|---|---|---|
| `both-open` / `steady-open` / `steady-open-late`: routers that let strangers' packets into their own system | 10 of 10 / 9 of 10 / 10 of 10 | 8.6 to 30.3 |
| `vpn-hotspot`: a first call from the hotspot, home behind a VPN, the tick on | 5 of 5 | 14.1, 25.4 |
| `hotspot`, and the first of `hotspot-again`; its second and third | 10 of 10; 10 of 10 | 8.9, 24.8; 6.4, 15.2 |
| `hotspot-half`; `vpn` | 5 of 5 each | 10.7, 19.7; 18.2, 22.5 |
| `hotspot-off`, `vpn-off`, `vpn-blocks` | none, as it must be | |
| `hotspot-moves`; `hotspot-home`; `hotspot-reopen`; `vpn-moves` | all of 15; 10; 15; 15 | 14.2, 46.0; 11.5, 19.4; 6.6, 13.2; 8.7, 24.8 |
| `hotspot-gap`, `-tunnel`: 20 s without network (756203d12) | 6 of 6 | 12.2, 26.3 |
| `hotspot-open` (756203d12) | 4 of 4 | 7.4 to 11.0 |
| `con-hotspot-stop`: stopped three times, then a call; `con-hotspot-closed`: the app at home closes (756203d12) | 1 row each | 7.2; back 5.0 after it opened |
| `hotspot-idle` (afe5b4265): an hour of silence | the line held | 123 kB sent, 162 kB got |

- **Routers that let strangers in:** a packet that reaches such a router before its own end has spoken to that address takes the port there, and the router then sends its own end's packets out by another. So the home's words from its second port, and the device's first ones, pass three routers only; one more socket asks the home's port whether the router itself answers, and if so the device's words stay short. **Not known:** how many routers a real phone network has before it changes the port. With only one provider's router between the homes `both-open` failed 10 of 10.
- **A call that isn't heard:** `steady-open` failed 1 of 10: the device's search had found few of the nodes. The call now goes out again after 12 s; the row hasn't run ten times since.
- **After a gap:** when nodes that were asked kept silent for 4 s and then one answers, the lookup library starts anew, once a call, and the call's time counts from there: such a call may last twice as long. **After a stopped call** the next one takes the home's same note again, for its address only. A call that names no port named before gets what is left of the running search.
- **What a call costs** (`WALKS=1`): 135.4 kB out and 308.7 in for three calls. The 84 kB of the earlier try for one first call isn't reached. A call that reads the home's note only when its last address stays silent would save most, at the price of some 12 s when that address has changed: not done, a choice to make.
- **The app closing:** lines have up to 0.7 s to get the last word out. Seen once in a test: a home that shares again and removes a device in the same second doesn't get the word to it.

## The security table: guard and test
| Row | Guard | Test |
|---|---|---|
| A stranger on the internet | `gate.rs` `judge`: only an address named by a sealed note reaches QUIC; nothing goes out to any other | `ten_thousand_packets_from_strangers_reach_nobody`, `only_the_address_counts_while_the_port_changes`, `sixteen_callers_and_nothing_goes_out_to_a_stranger` |
| Someone at a paired device's address without a key, or others behind its mobile address | `quic.rs` `Listed`: only this pair's certificate, ticked | `both_keys_are_pinned` |
| Pairing from away | `remote.rs` `Seat.away`: "pair" refused; never the door that a code opens; the inner key must be the outer one | `the_link_runs_inside_and_pairs_nobody` |
| A removed device, or one cut off | `Remotes::change` and `cut`, `Home::end`: line, question and secret are gone when the press returns; then a last word | `a_call_a_line_and_a_removal`, `a_pairing_hands_the_secret_and_remove_ends_everything`, `cut_off_it_has_to_be_paired_again_at_home` |
| Sharing off | `Home::stop` | `sharing_off_ends_the_line_and_keeps_the_tick` |
| A press that wrote one file of two | at the start, a device not on the list loses its secret | `a_device_that_is_not_on_the_list_loses_its_secret_at_the_start` |
| A device without the tick | it has no task and no socket at home | `without_the_tick_nothing_answers` |
| Whoever runs lookup nodes | sealed notes tied to their number; two nodes at least, three in four, for an address; two false alarms and a node is out | `a_note_opens_only_with_its_secret_its_side_and_its_number`, `one_node_can_not_lie_about_the_address`, `the_question_reads_three_marks_and_nothing_else`, `a_node_with_two_false_alarms_is_out`, `a_node_that_rings_for_nothing_is_asked_no_more` |
| Someone who asks our lookup client | a filter that refuses all; a port the system picks | `it_answers_nobody` |
| An old message again | numbers on disk before they count; no tickets, no early data; QUIC's own packet numbers; the same note again gives an address only, never a last word | `numbers_only_rise_also_after_a_restart_and_a_backup`, `a_number_that_is_not_on_disk_does_not_count`, `the_opening_message_names_nobody_and_offers_nothing_old`, `a_packet_sent_again_brings_nothing`, `a_note_read_by_a_call_that_ended_still_counts` (the lookup's half) |
| A flood | one look at a table a packet, 16 guests, 32 reads a turn | the 10,000 packets; `a_flood_lets_the_others_have_their_turn`; `a_call_gets_through_a_flood` |
| A false home | the pin in QUIC and in the link inside | `both_keys_are_pinned` |
| A paired device that names somebody else's address | only the open internet, no port under 1024; one address a search, 3,500 words of 48 bytes, 35 s, one search at a time; calling again gives no word and no second more | `a_note_names_only_the_open_internet`, `a_search_has_one_address_and_an_end`, `one_search_at_a_time`, `a_search_keeps_to_one_address_and_ends_with_every_press`, `another_call_takes_the_search_over_and_gets_no_word_more` |
| Another program on the same computer | the pipe takes the one connection made here, then its port is shut | `the_pipe_takes_only_its_own_connection` |
| Several packets in one read | each is looked at alone | `a_buffer_of_many_packets_is_sorted` |
| The switch and the ticks | `MANY` false; the tick round a VPN off until set, kept on disk; it goes off on a full disk too | `off_until_the_owner_says_yes`, `switched_off_nothing_is_searched`, `the_tick_round_the_vpn_is_off_until_set_and_stays`, `the_tick_round_goes_off_on_a_full_disk_too` |
| Somebody else speaks to one of the 256 sockets | only the pair's word, from the home's one address and port | `only_a_word_of_the_homes_hits_and_the_others_close` |
| An old line beside a new one; a link that never ends | the link gets the new one when the old one is gone; the closing app waits 0.7 s at most | `the_old_line_is_gone_before_the_new_one_carries_anything`, `a_link_that_never_ends_doesnt_hold_the_app_open` |

**Is each guard needed by its test?** Shown for 15 of far-road-2's 18, the page's 6 and the text's (above). Not shown: far-road's 33, far-road-3's 15 in Rust, far-road-4's, and the halt in `go_round`, without which the line ends all the same.

## Crates
Asked for: `quinn` 0.11.12, `mainline` 8.0.1, and `tokio` and `futures-core`, which were in the lock already; `curve25519-dalek` for the feature alone. `Cargo.lock` gained 26 packages with the first four. Licences: MIT, Apache-2.0, BSD-3-Clause, or a choice with one of them; all fine in a GPLv3 program. The workflow `windows-app` built the app at ae3859002 and dac0bbe7c; the road has not run on Windows. The crates' outside audits weren't looked up; the programs' sizes with and without them aren't known yet.
## Choices to look at
- A socket for each device, not one for all: another device's packets aren't let in at it, and a removed one's port goes with it.
- Paired again, the tick is off, though the device keeps its level. "Let in again" doesn't bring the line from away back. "Cut them off" reaches devices connected now or in the last 10 minutes, as before.
- If this road's file can't be read or written at a pairing, the pairing stands without this road, and both ends say so.
- The VPN tick is also shown while it is on and no VPN is seen, so that it can be taken off; a sentence, not a disabled tick, for a device paired before; the five minutes.
- Each end has one worker thread, so nothing of QUIC's goes out between setting a socket's hop limit for a short word and putting it back; a second thread would need another way.
- The page wasn't looked at in a browser, and the app's window was compiled, not opened.

## Next
0. The lines after "the connector's run" in `~/.local/state/openpmr/away-test/checks-de827de1d.txt` (`run.py`) go into "The joined state"; the test with a slow `adopt`.
1. After the owner's test the feature and its code are taken out: `once.rs`, `once_tests.rs`, `remote_once.rs`, `away_home.rs`, `away_test.py`, `away_once.py`, the lab's `once-*` rows and every line at `feature = "away-test"`.
2. `~/.cache/tmp/far-road-4/rest.sh`: 50 or so rows, the broken copies and the sizes on far-road-4's last commit; its figures go into that branch's report. Then the broken copies of far-road and far-road-3.
3. The choice about the cost, above. The Windows half of `near.rs` run on a real VPN. IPv6. The manual, once `FAR` may be true.
4. The security review, with `cargo audit`. `FAR` stays false until then, `MANY` until the owner's yes to Q223.
