# The direct line from away, switched off

29 Dec 2026, branch `far-road-6`. The device and the computer at home find each other through BitTorrent's public lookup network and then speak to each other alone, over QUIC, with no server and no opened port. The design is `docs/reports/own-road.md` on the branch `own-road`. This page says what the code does now; how it came about is in this file's history (far-road to far-road-5).

**It is off.** `FAR` (`far/mod.rs`) and `MANY` (`far/many.rs`) are false, and a test fails when either is true. Every socket of this road needs an `Allowed`, which only `allowed()` makes, and it gives none while `FAR` is false. No radio and no real lookup network took part in any test: loopback, and a sealed lab.

## What the code does (`app/link/src/far/`)

- **Pairing** happens at home only, on the same network. It hands the device a secret of its own and up to 16 lookup nodes. The tick "May connect from away" is kept for each device and is off until set.
- **The home** leaves a sealed note in the lookup network with its address, and asks one node every 3.3 s whether the device has left a call. It sends nothing to anybody but lookup nodes before a call with the pair's seal and a new number is there.
- **The place, the seal and the name in a question** are new every day (UTC). For 10 minutes after midnight the home asks at the old place too. A clock that is wrong by less than a day still finds the home.
- **The line** is QUIC with both ends' certificates pinned; inside it runs the link of `remote.rs`, which checks the keys again. A device from away listens and tunes and stops a sending. It never starts one.
- **Many ports** (behind `MANY`): a device whose network changes the port with every destination opens 256 sockets, and the home says at most 3,500 words in 35 s to that one address, one search at a time, the same address again after 60 s.
- **Round a VPN,** behind a tick at home that is off: only this line's own socket leaves by the real network card, and only when the ordinary way out changes its port.
- **Again by itself:** a line in use is over 2 s after something was sent and nothing came back. The device calls again at once, then after 3, 5, 10, 30 and every 60 s; after five tries without a line it asks the lookup network every 5 minutes only.
- **The end:** Remove and "Cut them off" end the line, the question and the secret before the press returns, and the cut takes the tick off every device. Sharing off ends the line and keeps the secret and the tick.
- **The lookup library** is a copy of `mainline` 8.0.1 (`app/third-party/mainline/`, MIT) with four small changes, listed in its `OPENPMR.md`.

## New since the security review's second half (far-road-6)

| What | Now | Test |
|---|---|---|
| Two errors by which Windows speaks of packets sent earlier | passed over; 1,000 in a row without even an empty read between them end the socket, so an error that stays can't keep a processor busy | `a_packet_that_a_router_ended_doesnt_end_the_socket`, `an_error_that_stays_ends_the_socket_and_many_with_pauses_dont` |
| A walk through slow lookup nodes | visits nobody new after 20 s; 200 visits at most, as before | `a_slow_walk_ends_in_time` |
| The address that nodes name as this computer's own | gets the library's ping only when it is on the open internet | `an_address_that_nodes_name_as_ours_gets_no_packet_either` |
| The last tick goes off, or its device is paired anew | the lookup library ends once every last word is out; the next tick starts a new one | `the_last_tick_off_ends_the_lookup_library`, `the_lookup_library_stays_until_every_last_word_is_out`, `a_new_pairing_of_the_only_ticked_device_ends_the_library_too` |
| After the computer slept | the note's age is counted by the clock too, so the home leaves it again at once and not up to an hour later | `a_note_is_old_by_either_clock`, `after_sleep_the_home_leaves_its_note_again` |
| A full disk at home | a call whose number can't be written opens nothing, isn't held against the node, and is read again after 5 s, then 10, up to 320 | `a_full_disk_is_not_the_nodes_fault`, `a_call_gets_in_once_the_disk_has_room` |
| No socket for a device | the page says so, and it is tried again every 30 s | `a_device_without_a_socket_is_told_of_and_tried_again` |

The patch was read a second time before it was taken. Added to it: the limit on the errors passed over; the count of last words, without which the first of two devices to lose the tick could have taken the library from the second; and the new pairing, which also takes a tick off.

Six of these tests, two of them for guards that stood already (a number counts only once it is written; sharing off ends the search), ran on the code before the mends (f174ec5a2): the four for mends failed, the two passed, all as they should. **Not run yet:** each guard of this half taken out by itself, 18 of them, the two standing ones included (Runs).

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

- **The review's patch as it was handed over,** on f174ec5a2: 94 passed, 1 failed. The failure was the test's own: a device that calls in the seconds after the tick is set again still finds the last "off", once. The test now calls again after that answer.
- **The slow walk** (60 nodes, each 0.9 s, each naming the next): 54.4 s before, 20.9 s now.
- **The mends of this job,** on 2f775881a: 14 new tests, 13 passed; the fourteenth is the one above, mended after that run and not run again yet. The page's tests: 13 passed.
- **Not run yet, as merge checks held the computer:** the fuzzing and the floods, all the road's tests and the link's others on the last commit, the guards, the connector's tests, `cargo check` of the app, and the lab's rows. So whether 20 s for a walk is enough from a slow phone network isn't shown: by reading it is, since a node that stays silent costs 2 s and holds up no other.

### Next
The runs above are started and wait for the computer: `~/.cache/tmp/far-road-6/chain2.sh`, results in `chain.out` there, those of the fuzzing and floods in `~/.cache/tmp/review-far-road-2/work/run2.out`. Read both, put the figures here and in the review file, mend what fails (`all.sh BIN PART...` runs one part again), then delete both folders.

## Before the line may be switched on for everybody

1. **A call to a real Windows home:** one that fails, then a second one that gets in, and a look that no error keeps the program busy. The workflow has compiled the Windows half; it has never run, its way past a VPN (`IP_UNICAST_IF`) and its list of neighbours included.
2. **The crates:** `serde_json` and `zbus` brought up to date on `master`.
3. **The real lookup network and a real phone network.** All figures here are the lab's. How many routers a phone network has before it changes the port isn't known.
4. **The page's words:** that a lookup node can tell that this computer runs OpenPMR's direct line. And the page seen in a browser, the app's window opened.
5. **The one-time text of `away-test`** looked at as this road was. It changes the same files (`home.rs`, `device.rs`, `book.rs`, `remote.rs`, `lookup.rs`).
6. **The owner's yes** to `FAR`, and to `MANY` by itself (Q223).

Open, and not in the way of it:

- A try in which no lookup node answered counts among the device's five tries (`reach.rs`), and it is then slow to ask again.
- A socket that ends for good while the app runs isn't replaced before the next call, tick or start.
- What a call costs: about 65 kB out and 143 in at the best (far-road-5). Reading the home's note only when its last address stays silent would save most, for some 12 s more when that address has changed.
- With one provider's router alone between two homes whose routers both let strangers' packets into their own system there was no line (10 of 10, far-road).
- On macOS nothing says what a network card is, so no device pairs there and there is no direct line. No IPv6. The manual's page is to be written.

## The one-time text: the first test from away
In `away-test.md`, with the real runs, the join of this branch with `away-test`, and the real radio at home.
