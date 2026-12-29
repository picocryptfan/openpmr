# The direct line from away, switched off

29 Dec 2026, branch `far-road-7`. The device and the computer at home find each other through BitTorrent's public lookup network and then speak to each other alone, over QUIC, with no server and no opened port. The design is `docs/reports/own-road.md` on the branch `own-road`. This page says what the code does now; how it came about is in this file's history (far-road to far-road-6).

**It is off.** `FAR` (`far/mod.rs`) is one switch for each system, `LINUX`, `WINDOWS` and `MACOS`, so that Linux can go on alone. All three are false, `MANY` (the port search) follows them, and a test for each fails when it is true. Every socket of this road needs an `Allowed`, which only `allowed()` makes, and it gives none while `FAR` is false. No radio and no real lookup network took part in any test: loopback, and a sealed lab.

## What the code does (`app/link/src/far/`)

- **Pairing** happens at home only, on the same network. It hands the device a secret of its own and up to 16 lookup nodes. The tick "May connect from away" is kept for each device and is off until set.
- **The home** leaves a sealed note in the lookup network with its address, and asks one node every 3.3 s whether the device has left a call. It sends nothing to anybody but lookup nodes before a call with the pair's seal and a new number is there.
- **The place, the seal and the name in a question** are new every day (UTC). For 10 minutes after midnight the home asks at the old place too. A clock that is wrong by less than a day still finds the home.
- **The line** is QUIC with both ends' certificates pinned; inside it runs the link of `remote.rs`, which checks the keys again. A device from away listens and tunes and stops a sending. It never starts one.
- **Many ports** (a part of the line, with no tick of its own; the page says what it sends): a device whose network changes the port with every destination opens 256 sockets, and the home says at most 3,500 words in 35 s to that one address, one search at a time, the same address again after 60 s.
- **Round a VPN,** behind a tick at home that is off: only this line's own socket leaves by the real network card, and only when the ordinary way out changes its port.
- **Again by itself:** a line in use is over 2 s after something was sent and nothing came back. The device calls again at once, then after 3, 5, 10, 30 and every 60 s; after five tries without a line it asks the lookup network every 5 minutes only. A try in which no lookup node answered is none of the five, and the connector waits 10 s at most after it: most likely there was no network. The app itself was not changed there.
- **"Stay reachable from away"** (`book.rs`, `Stay`): 6 hours, 24 hours (at first), 7 days or always, for all ticked devices together. The time begins with the first tick or by "Start the time again"; the page says when it ends. Until then a device calls as often as it likes. It goes by the clock, over a restart of the app and the computer. A second tick makes it no longer, nor does a clock set back by more than 5 minutes. At its end lines, sockets and questions end, the device is told, and the ticks stay.
- **What was tried:** `remote-far-tries.txt` in each end's own folder, the last 50 tries, one line each: note found, call left, own port steady or changing, search and its tries, why it ended. No address, key or name is in it.
- **The end:** Remove and "Cut them off" end the line, the question and the secret before the press returns, and the cut takes the tick off every device. Sharing off ends the line and keeps the secret and the tick.
- **The lookup library** is a copy of `mainline` 8.0.1 (`app/third-party/mainline/`, MIT) with four small changes, listed in its `OPENPMR.md`.

## New in far-road-7

- **`both-open` (both routers take strangers' packets for themselves) failed now and then.** Cause, from the routers' tables of the failed runs: when the home hears of the call before the device has read where the home is, the home's word reaches the device's router first. That router makes an entry of its own for it, and then sends all the device's words to the home from another port (37838 became 26539 in one run), those to the home's second port too. No note names that port, so both ends speak past each other. It is no fault of far-road-2 to -6: the code of far-road (fae229c34, 10 of 10 that morning) failed too, 1 of 12, and 3 of 3 times with the home made to speak first.
- **Mend** (f34fb2b9c): for 12 s, or until the device is heard, the home's words from its first port are short ones as well: they open its own router and never reach the other. Where either end's port changes they are full ones as before. New row `both-open-late`: the home speaks first for certain.
- **A device that knew 166 nodes found nothing on the real network** (376ceb435, from the test from away): the nodes a walk begins with counted among its 200 visits. Now they don't, and both ends begin with the 16 that answered last, with all only when none of those answers (e601c0249). Tests: `a_new_pair_with_full_books_gets_its_line_and_begins_with_a_few_nodes` (180 more in each book), `a_book_that_begins_with_nodes_that_are_gone_still_gets_a_line` (150 dead ones first). **A home without an address** is no longer said to be looked for at home (c78abd749).
- **At home while it looks from away** (555df5de1): the address at home is tried again every 3 s beside a search from away, and a refusal there (cut off, removed) is the last word at once. It counts only from the computer with the right pin; one that breaks off before it has shown who it is ends nothing. Test: `while_it_looks_from_away_the_home_at_its_address_is_heard`.
- **The connector** (dcdb2bf37, fe667dab1): no `state` before the radio has said where it is, but for the answer to a stop. `--internet` prints what the program reaches, `[]` while the line is off. **For the join with `connector-page`:** in `pack.sh`, after the line that copies `connector.json`: `net=$("$program" --internet); [ "$net" = "[]" ] || sed -i "s|^  \"licence\"|  \"internet\": $net,\n&|" "$to/connector.json"`.
- **From one network to another,** 20 s with none between (rows `other*`, 918fc4b3c), from the moment there is a network again to the next line. The lab's program calls again at once; the app first tries the address at home for up to 1.5 s. Another router, the line in use: 3.5 to 6.7 s (6 moves). The program ended on the one and started on the other: 2.0 to 4.8 s (6). A network that changes the port: 9.3 and 10.0 s, and 3.0 to 3.8 s back again. Meanwhile the page says that it looks from away, or, once a try had no network, that the lookup network did not answer. Not measured: the finished app and connector on such a move, and a gap longer than one try (40 s, 60 s with the search), after which the connector's pause of up to 10 s comes on top.

## The security table: guard and test

| Row | Guard | Test |
|---|---|---|
| A stranger on the internet | only an address that a sealed note named reaches QUIC; nothing goes out to any other (`gate.rs`) | `ten_thousand_packets_from_strangers_reach_nobody`, `only_the_address_counts_while_the_port_changes`, `sixteen_callers_and_nothing_goes_out_to_a_stranger` |
| Someone at a device's address without a key | only this pair's certificate, ticked; handshakes side by side; "heard" is only the pair's word or what QUIC could open | `both_keys_are_pinned`, `silent_strangers_at_the_devices_address_dont_hold_the_door`, `a_packet_with_quics_bit_is_not_the_other_end_heard` |
| A false home | the pin in QUIC and in the link inside | `both_keys_are_pinned` |
| Pairing from away | refused; the inner key must be the outer one | `the_link_runs_inside_and_pairs_nobody` |
| A device removed, cut off, or without the tick | line, question and secret are gone when the press returns; without the tick it has no socket at home | `a_call_a_line_and_a_removal`, `cut_off_it_has_to_be_paired_again_at_home`, `cutting_off_takes_the_tick_off_every_device`, `without_the_tick_nothing_answers` |
| Sharing off | line, socket, question and search end; a last word follows | `sharing_off_ends_the_line_and_keeps_the_tick`, `a_search_ends_with_sharing_off_while_the_last_word_waits` |
| A secret that was forgotten, replaced, or comes back from a backup | each change begins with what is on disk; a device not on the list loses its secret at the start; the file is its owner's alone | `a_forgotten_homes_secret_stays_forgotten`, `a_new_secret_survives_a_running_call`, `a_device_that_is_not_on_the_list_loses_its_secret_at_the_start`, `a_file_from_a_backup_is_its_owners_alone_again` |
| A device with another device's secret | the key it shows must be this pair's | `another_devices_secret_opens_nothing` |
| An old message again | a number counts once, and only when it is on disk; no tickets, no early data | `numbers_only_rise_also_after_a_restart_and_a_backup`, `a_number_counts_only_once_it_is_written`, `the_opening_message_names_nobody_and_offers_nothing_old`, `a_packet_sent_again_brings_nothing` |
| Lookup nodes, day after day | the home has another place, seal, name and question number every day, and starts its library afresh. The device's library begins with nodes it knew before: where its own address is the same on both days, those can tie the two | `nothing_of_one_day_is_seen_on_the_next`, `over_midnight_the_line_stands_and_the_old_nodes_hear_nothing_of_the_new_place` |
| Lookup nodes that say what isn't so | two nodes at least, three in four, for an address; two false alarms and a node is out for an hour; 6 notes an hour at once, then one every 90 s; a last word counts only when nothing newer is found | `one_node_can_not_lie_about_the_address`, `a_node_with_two_false_alarms_is_out`, `a_node_that_rang_falsely_stays_out_when_nodes_are_chosen_anew`, `two_nodes_that_name_another_address_dont_keep_the_home_writing`, `an_old_last_word_beside_the_newer_note_doesnt_count` |
| Lookup nodes that name other people's addresses | only the open internet is asked; a walk has an end in visits and in time | `an_address_that_may_not_be_asked_gets_no_packet`, `a_walk_that_is_led_on_ends`, `a_node_names_the_homes_own_network` |
| Lookup nodes that look at the questions | the questions name no person, radio or device, but their form is always the same: a node can tell that a computer at this address runs OpenPMR's direct line | none; the page has to say so |
| Someone who asks our lookup client | it answers nobody | `it_answers_nobody` |
| A paired device that names somebody else's address | the open internet only, no port under 1024, eight ports, one address a search, a rest of 60 s for each | `a_note_names_only_the_open_internet`, `a_call_that_names_one_address_three_times_gets_no_more_words`, `a_search_has_one_address_and_an_end`, `one_search_at_a_time`, `two_addresses_in_turn_each_get_their_rest`, `another_call_takes_the_search_over_and_gets_no_word_more` |
| A flood | one look at a table a packet, 16 guests, 32 reads a turn | `a_flood_lets_the_others_have_their_turn`, `a_call_gets_through_a_flood`, `a_buffer_of_many_packets_is_sorted` |
| Another program on the same computer | the pipe takes the one connection made here, then its port is shut | `the_pipe_takes_only_its_own_connection` |
| An old line beside a new one | the link gets the new one when the old one is gone | `the_old_line_is_gone_before_the_new_one_carries_anything` |

## Runs

- **Before this job,** on 861fb1d62 (far-road-6): the floods and the fuzzing passed, 38 of the lab's rows were ok, and `both-open` 7 of 9.
- **The lab after the mend of `both-open`** (e601c0249, a quiet computer): `both-open` 10 of 10 in 3.6 to 10.7 s, `both-open-late` 5 of 5. Before it: fae229c34 11 of 12 and 0 of 3. **Not a proof:** 11 of 12 and 0 of 5 that this job first took for 861fb1d62 were from a copy with guards taken out, which cargo had left in the build folder; the right one hasn't run in `both-open-late`. One more row failed at c78abd749 with a load of 28: a line after 29.8 s, a right entry at both routers, and nothing came back on it. **The other rows,** no stray packet in any. On e601c0249: `other`, `other-app`, `other-hotspot`, `steady`, `steady-open`, `away-open`, `hotspot-home` (back after 11.9 and 20.4 s), `vpn`, `off`, `stray`. On c78abd749: `hotspot`, `hotspot-open`, `hotspot-moves` (31.8, 10.7, 9.2 s), `again`, `again-open`, `steady-open-late`.
- **All of the link's tests** on 555df5de1: 306 passed, 0 failed, 6 ignored (the lab's own among them). The app's `cargo check`: right. The page's test: 14 passed. **The connector's `run.py`, the line from away on in a copy** without any network: before 555df5de1 `line_ends` 10 right and 1 failed, `home_closes` 3 and 3; after it 11 and 6 right, 0 failed, and `line_works` 31 right.
- **`run.py` as everybody gets it,** with `check.py`, on 555df5de1: 136 right, 2 failed, both the answer to a stop before hello. fe667dab1 is to mend that and is **not shown to**: its run used an older program by mistake. The new check on `state` fails with an older connector ([0, 0, 7074000]).
- **Not run:** each new guard taken out by itself; the lab's rows with the connector; `hotspot-idle`, `*midnight` and `clock-*` again.

### Next
1. `~/.cache/tmp/far-road-7/seventh.sh` when no merge check runs, about 20 minutes: the last connector's whole `run.py`, and the rows before the mend with the right program. Then that folder goes.
2. Merge `far-road-7` into `away-test` (its own list has the rest: a text that isn't whole says its sentence twice). There `--hours` and "Stay reachable from away" meet in `home.rs` and `book.rs`: a pair of the test needs its time begun (`set_stay`), or nobody gets in.

## Before the line may be switched on for everybody

1. **A call to a real Windows home:** one that fails, then a second one that gets in, and a look that no error keeps the program busy. The workflow has compiled the Windows half; it has never run, its way past a VPN (`IP_UNICAST_IF`) and its list of neighbours included.
2. **The crates:** `serde_json` and `zbus` brought up to date on `master`.
3. **The real lookup network and a real phone network.** All figures here are the lab's. How many routers a phone network has before it changes the port isn't known.
4. **The page's words:** that a lookup node can tell that this computer runs OpenPMR's direct line. And the page seen in a browser, the app's window opened.
5. **The one-time text of `away-test`** looked at as this road was. It changes the same files (`home.rs`, `device.rs`, `book.rs`, `remote.rs`, `lookup.rs`).
6. **The owner's yes** to `FAR`, for each system. Point 1 holds up Windows alone.

Open, and not in the way of it:

- A socket that ends for good while the app runs isn't replaced before the next call, tick or start.
- What a call costs: about 65 kB out and 143 in at the best (far-road-5). Reading the home's note only when its last address stays silent would save most, for some 12 s more when that address has changed.
- With one provider's router alone between two homes whose routers both let strangers' packets into their own system there was no line (10 of 10, far-road).
- On macOS nothing says what a network card is, so no device pairs there and there is no direct line. No IPv6. The manual's page is to be written.

## The one-time text: the first test from away
In `away-test.md`, with the real runs, the join of this branch with `away-test`, and the real radio at home.
