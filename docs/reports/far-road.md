# The direct line from away, first half, switched off (far-road)
29 Dec 2026. Branch `far-road` from `remote-link` at 8f7e08a6c. The design is `docs/reports/own-road.md` on the branch `own-road`. No radio, no firmware build, no packet to the real lookup network: tests on loopback and in a sealed lab only.
## What stands
- `app/link/src/far/`: the notes and their keys (`record.rs`), what is kept on disk (`book.rs`), the lookup client (`lookup.rs`), the question to one node (`question.rs`), the wrapper in front of QUIC (`gate.rs`), QUIC with both keys pinned (`quic.rs`), the pipe into the link as it is (`pipe.rs`), one socket (`port.rs`), the home's end (`home.rs`) and the device's (`device.rs`).
- **Off.** `FAR` is false; a test fails if it is true. Every socket of the road needs an `Allowed`, which only `allowed()` makes, and it gives none while `FAR` is false; a test counts the places that open a socket. Switched off, no file of this road is read or written (`switched_off_the_book_stays_shut`). The recorder: with sharing on and a device ticked for away, the home sent 0 packets and 0 bytes in 20 s (row `off`); a stray packet sent on purpose was counted (row `stray`).
- **The wiring (f40baee4d), all of it dead while `FAR` is false.** A pairing hands the device a secret of its own and up to 16 lookup nodes, in the session the code has just proven, and only where `near` holds. The tick "May connect from away" is kept per device and is off (`Remotes::away`; `Status` tells it). Remove and "Cut them off" end the device's line, question and secret before the press returns. Sharing off ends the line and the question and keeps the secret and the tick, as the design says. A device that was cut off or removed has to be paired again at home to come back this way.
- **In the lab** (`app/link/lab/far-lab.sh`; both ends our own program, 40 lookup nodes of the library's own, 20 ms and 0.5 % loss each way at each home's router, and now two providers' routers between the homes). Four rows at a time, beside a merge check and other jobs, load 40 to 56 on 8 CPUs, so the seconds are worse than on a quiet computer:

| Row | A line, 25 of 25 echoes back, no stray | Seconds |
|---|---|---|
| `steady`, `away-open` | 1 of 1 each | 9.0, 8.6 |
| `again`, `again-open`: three calls in a row | 3 of 3 each | first 6.0, 18.3 |
| `both-open`: both routers let strangers' packets into their own system | **10 of 10** | 10.9 to 30.3 |
| `steady-open`: the home's router does | **9 of 10** | 8.6 to 18.3 |
| `steady-open-late`: the same, the device silent for 9 s | 10 of 10 | 9.9 to 29.3 |

- **`both-open`: why, and the mend.** The program before the mend: 0 of 3 with one provider's router, 0 of 1 with two. The routers' own tables show it: a packet that reached such a router before its own end had spoken to that address held the port there, and the router then sent its own end's packets out by another port (in one run the device's 46897 became 21266), which the other side doesn't expect. Now the home's words from its second port may pass three routers only. They open the home's router and end in a provider's network, so the device speaks first through its own. Once the device is heard, or 20 s into the call, the words go all the way.
- **Where the mend doesn't help:** with only one provider's router between the homes the short words still arrive, and `both-open` failed 10 of 10 there. Two instead of three would mend that, and lose a home with two routers of its own, which today's second port covers. How common either is isn't known.
- **Open: a call that isn't heard.** `steady-open` failed 1 of 10 here, and 1 of 10 and 4 of 10 (`-late`) in the lab with one provider's router. In all six the home never heard the call, and the device's search had found only 1 to 17 of the 40 nodes. The device leaves its call once and never again. The loaded computer is the likely reason for the poor search; a quiet run would settle that. Leaving the call again, after a new search, when no word has come would help in either case.
## The security table: guard and test
Every test here passes with its guard. That each one **fails without it is not shown yet**: `broken.py` takes out 33 guards one at a time, each text checked to be there once, and hasn't run (a merge check held the computer).

| Row | Guard | Test |
|---|---|---|
| A stranger on the internet | `gate.rs` `judge`: only an address named by a sealed note reaches QUIC; nothing goes out to any other | `ten_thousand_packets_from_strangers_reach_nobody`, `only_the_address_counts_while_the_port_changes`, `sixteen_callers_and_nothing_goes_out_to_a_stranger` |
| Someone at a paired device's address without a key | `quic.rs` `Listed`: only this pair's certificate, ticked | `both_keys_are_pinned` |
| Pairing from away | `remote.rs` `Seat.away`: "pair" refused; never the door that a code opens; the inner key must be the outer one | `the_link_runs_inside_and_pairs_nobody` |
| A removed device, or one cut off | `Remotes::change` and `cut`, `Home::end`: line, question and secret are gone when the press returns; then a last word | `a_call_a_line_and_a_removal`, `a_pairing_hands_the_secret_and_remove_ends_everything`, `cut_off_it_has_to_be_paired_again_at_home` |
| Sharing off | `Home::stop` | `sharing_off_ends_the_line_and_keeps_the_tick` |
| A press that wrote one file of two | at the start, a device not on the list loses its secret | `a_device_that_is_not_on_the_list_loses_its_secret_at_the_start` |
| A device without the tick | it has no task and no socket at home | `without_the_tick_nothing_answers` |
| Whoever runs lookup nodes | sealed notes tied to their number; two nodes at least, three in four, for an address; two false alarms and a node is out | `a_note_opens_only_with_its_secret_its_side_and_its_number`, `one_node_can_not_lie_about_the_address`, `the_question_reads_three_marks_and_nothing_else` (200,000 broken answers), `a_node_with_two_false_alarms_is_out`, `a_node_that_rings_for_nothing_is_asked_no_more` |
| Someone who asks our lookup client | a filter that refuses all; a port the system picks | `it_answers_nobody` (as a server, where the library ends up by itself) |
| An old message again | numbers on disk before they count; no tickets, no early data; QUIC's own packet numbers | `numbers_only_rise_also_after_a_restart_and_a_backup`, `a_number_that_is_not_on_disk_does_not_count`, `the_opening_message_names_nobody_and_offers_nothing_old`, `a_packet_sent_again_brings_nothing` (each packet twice, then the whole line again; that guard is the library's and can't be taken out) |
| A flood | one look at a table a packet, 16 guests, 32 reads a turn | the 10,000 packets; `a_flood_lets_the_others_have_their_turn`; `a_call_gets_through_a_flood` (30,600 packets at the home's port, 100 echoes in 0.15 s) |
| A false home | the pin in QUIC and in the link inside | `both_keys_are_pinned` |
| A paired device that names somebody else's address | a note may name only the open internet, no port under 1024 | `a_note_names_only_the_open_internet` |
| Another program on the same computer | the pipe takes the one connection made here, then its port is shut | `the_pipe_takes_only_its_own_connection` |
| Several packets in one read | each is looked at alone | `a_buffer_of_many_packets_is_sorted` (20,000 made-up buffers) |

## Crates
Asked for: `quinn` 0.11.12, `mainline` 8.0.1, and `tokio` and `futures-core`, which were in the lock already. `Cargo.lock` gains 26 packages and its format goes from 3 to 4. Licences: MIT, Apache-2.0, BSD-3-Clause, or a choice with one of them; all fine in a GPLv3 program. No new library outside Rust: `js-sys`, now named in `connector/tests/needs.rs`, comes only into a build for a web browser. On the tree before `remote-link` was merged in, both crates passed `cargo check` with 1.88.0, the project's least, and for `x86_64-pc-windows-gnu` with stand-ins for the C compiler and cmake; **nothing was linked or run on Windows**. The crates' outside audits weren't looked up. The sizes of the two programs with and without the crates are **not known yet**.
## Checks
- On f40baee4d: the link's tests 237 passed, 0 failed, 5 ignored; the connector's 2 passed. The merge of `remote-link` first showed two failures, mended in bf9f04f43: `js-sys` wasn't on the list, and the pairing rule's own test wants `near` decided by `near.rs` alone, so the line from away is now refused beside it.
- The lab's rows: the test program of f40baee4d, with this commit's lab script.
## Choices to look at
- **A socket for each device,** not one for all: another device's packets aren't let in at it, and a removed one's port goes with it.
- **Paired again, the tick is off,** though the device keeps its level. "Let in again" doesn't bring the line from away back.
- "Cut them off" reaches whom it reached before: devices connected now or in the last 10 minutes. A ticked device seen earlier keeps its secret, as it keeps its place on the home network.
- If this road's file can't be read or written at a pairing, the pairing stands without this road, and both ends say so.
- The short words set the socket's hop limit and put it back. Each end has one worker thread, so nothing of QUIC's goes out in between; a second thread would need another way.
- The question reads a fourth mark, `3:seqi`: some nodes send an old note though asked for a newer one. The library pings the home's outside address to see whether strangers get in; the recorder counts that as known.
- QUIC ends after 50 s of silence. "2 s without a packet means broken" belongs to taking the line over, in the second half.
## From a hotspot, round a VPN and on the move (far-road-2, 29 Dec 2026)
Branch `far-road-2` from `far-road` at fae229c34. `FAR` stays false, and what follows has two switches more, both off.
- **Many ports (`many.rs`), behind `MANY`, a line of its own, false** (Q223; a test holds it). When the device's port changes, it opens 256 sockets towards the home's one port once its note is out. The home, if its own port is steady, says a word to ports of that one address: 100 a second, 3,500 and 35 s at most, near the named ones first, one search at a time for the whole home, and the same address again only after 60 s. The socket that hears the home goes to QUIC; the others close when the line is there or the call ends. A search ends with a line, a new address, Remove, Cut them off, the tick and sharing off.
- **Round a VPN, behind a tick at home, off** (`Home::go_round`, Q222; its tick is on the page since far-road-3). Only when the lookup nodes see the ordinary way out change its port: a second socket, held to the real network card (`near.rs`), asks them too, and takes over when its port is steady. Only this line's own socket goes that way; the lookup library's stays in the VPN. `Home::round` says what came of it: past the VPN, blocked, no help, no card. Blocked is left alone and looked at again after a minute. `SO_BINDTODEVICE` ran in the lab; **`IP_UNICAST_IF` for Windows was only read: the Windows target isn't on this computer, so it hasn't even been compiled.**
- **A call goes out again** after 12 s without a word from the home, after a new search for its place, under a new number. For the home a second call from the same address is the same call.
- **A line in use is over 2 s after something was sent and no packet came back,** at both ends; a silent line isn't. Then both ends ask for their outside address anew. The home hands a new line to the link only when nothing of the old one is left. `device::call` makes one line: calling again after a break is the caller's loop (the lab's `hold`, the connector, the app's page).

**The lab's rows** (afe5b4265; the hotspot of `tools/road-try/lab2.sh`; the many ports on; 63 rows, no stray in any). **Not on a quiet computer:** up to three at a time, most of them beside a merge check, load up to 53 on 8 CPUs, so the seconds are to be measured again. Seconds and kB (sent and got, IP and UDP headers in) are middle and worst, up to the line.

| Row | A line | Seconds | kB |
|---|---|---|---|
| **`vpn-hotspot`, the case that decides:** a first call from the hotspot, home behind a VPN, the tick on | 5 of 5 | 14.1, 25.4 | 276, 348 |
| A first call from the hotspot (`hotspot`, and the first of `hotspot-again`) | 10 of 10 | 8.9, 24.8 | 198, 309 |
| The second and third call (`hotspot-again`) | 10 of 10 | 6.4, 15.2 | 202, 276 |
| `hotspot-half`: half of the port numbers | 5 of 5 | 10.7, 19.7 | 200, 262 |
| `vpn`: the device's port steady, home behind a VPN, the tick on | 5 of 5 | 18.2, 22.5 | 214, 234 |
| `hotspot-open`: the home's router lets strangers into its own system | **1 of 5** | 16.4 | 246 |
| `hotspot-off`, `vpn-off`, `vpn-blocks` | none, as it must be; nothing searched; `vpn-blocks` says "Blocked" | 40 | |
| `hotspot-moves`: the address changes in a line in use | 15 of 15 moves | 14.2, 46.0 | |
| `hotspot-home`: the home's address changes | 10 of 10 | 11.5, 19.4 | |
| `hotspot-reopen`: the app killed and opened again | 15 of 15 | 6.6, 13.2 | |
| `hotspot-gap`, `-tunnel`: 20 s without network, a new address or the same | **back late:** 18 of 20 before the next one (2 more never broke) | 33 to 34, 65.7 | |
| `vpn-moves`: as `hotspot-moves`, home behind a VPN | 15 of 15 | 8.7, 24.8 | |

- **`hotspot-open`, open:** the device's 256 words reach such a router before the home has spoken to those ports, and it then sends the home's words out by another port. It is the fault of `both-open`; short words from the device would have to pass its own two routers first. Not tried.
- **After a gap, open, cause seen in one row:** the call that begins inside the gap starts the lookup library with nobody to answer, and runs its whole 40 s (one lasted 40.6 s) before the next one works. The mend is in Next.
- **The cost is more than the try's** 84 kB for a first call and 33 kB for a return. A return is no cheaper than a first call here. Which part of it is the library's walks isn't measured.
### New rows for the security table
| Row | Guard | Test |
|---|---|---|
| A paired device that names somebody else's address, with many ports | one address a search, 3,500 words of 48 bytes, 35 s, one search at a time, none on a port under 1024 | `a_search_has_one_address_and_an_end`, `one_search_at_a_time`, `a_search_keeps_to_one_address_and_ends_with_every_press` |
| The switch and the tick | `MANY` false; the tick off until set, kept on disk | `off_until_the_owner_says_yes`, `switched_off_nothing_is_searched`, `the_tick_round_the_vpn_is_off_until_set_and_stays` |
| Somebody else speaks to one of the 256 sockets | only the pair's word, from the home's one address and port | `only_a_word_of_the_homes_hits_and_the_others_close` |
| Others behind the device's mobile address, whom a word reaches by chance | they learn the home's address and port, and get as far as TLS there, which wants a listed key | `both_keys_are_pinned` (as before) |
| An old line beside a new one | the link gets the new one when the old one is gone | `the_old_line_is_gone_before_the_new_one_carries_anything` |

Broken copies (`broken2.py`, on 2a5517b02): of 18 guards taken out one at a time, 15 were caught by their test, and `MANY` set to true no longer compiles its own test. **Two are not shown:** without the wait for the old line, `the_old_line_is_gone_before_the_new_one_carries_anything` passes too, as the old line happened to end first; without the halt in `go_round` the line ends all the same, as starting the pair anew ends the old one. The first run compiled nothing: the copy lacked `firmware/`, which the link tests read. `broken.py` of far-road has the same fault.
Tests on afe5b4265: the link 248 passed, 0 failed, 5 ignored; the connector 2 passed. The app: `cargo check` passes on 2a5517b02. The idle hour (`hotspot-idle`) began at 09:13 UTC and ends about 10:15; its line comes in `idle.log`. `a_call_a_line_and_a_removal` failed once: it gave the home 0.5 s to choose the meeting nodes, which takes about 5 s after its start. It now waits up to 12 s for the same thing.
## The page, the words and the device's end (far-road-3, 29 Dec 2026)
Branch `far-road-3` from `far-road-2` at ae3859002, with `master` 2ed3b7d9f merged in (no conflict). `FAR` and `MANY` stay false. No radio and no real network.
- **The home's page** (`web/remote-ui.js`), only when the app says it has this road: the tick "May connect from away" for each device, off at first; what it lets a device do, that strangers' computers of the lookup network can see both internet addresses, and that sharing must be on and the computer awake. A device paired before: "pair it again at home to use this", no tick. Each refusal ("off", "cut", "no such pair", a full disk) has a sentence that says what to do; it stays beside the tick, which goes back. A road that couldn't start says so.
- **Round a VPN:** the tick is offered when the system sends from a card that isn't a real one while a real one leads out (`near::vpn`). It says what goes round (the connection, and the questions that find the way for it) and that strangers then see the home's own address. For each device the page says what came of it. The many ports have no switch.
- **The device's end** (`app/link/src/reach.rs`, for the connector and the app): the addresses at home first, 1.5 s ahead or until they have all failed. A wrong pin goes on to the next address and doesn't end the attempt. The first computer that shows the pin gets the hello and the other way ends before it has said one, since a second hello ends the first line at home. A stop ends every phase; a call stopped has closed its sockets when it returns.
- **Again by itself:** at once after a line from away that stood for 10 s, else after 3, 5, 10, 30, then every 60 s. After five tries without a line the lookup network is asked every 5 minutes only, since each time costs about 0.2 MB of perhaps mobile data; the home addresses are tried every time. A person's Connect asks at once.
- **What it says:** while it looks, that it does and that it takes about a minute at the most. When it gives up, that from here nobody can tell a computer that is off from sharing off or the tick off. The connector's new message `road` (way, state, most, again, text) is in `tools/radio-connector/design.md`; `radio` with name null carries the same words, so a program without it loses nothing.
- **A pairing whose secret couldn't be kept** says so at both ends. When it was the device's disk, the home forgets the secret too.

**The lab** (`far-lab.sh`, rows `con-*`: the finished connector as the device, the app without its window at home on the pretend radio, paired by a code; a copy with both switches true, built for the lab alone). Two at a time, with another job's idle hour beside them, load about 10 to 16 on 8 CPUs. No stray in any row.

| Row | Result |
|---|---|
| `con-steady`, `con-hotspot` | a line after 5.6 and 18.6 s; tunes, never sends; no packet in the 10 s after its end |
| `con-steady-stop`, 2 runs with the last script | ended 0.7, 4 and 9 s in: over within 0.4 s, no packet in the 10 s after. The next line after 4.1 s, both times |
| `con-hotspot-stop`, 2 runs | the stops as above. **The next line didn't come within 100 s, both times** (below) |
| `con-hotspot-moves` | 3 of 3: noticed after 3.5 s, back after 11.4 to 13.9 s |
| `con-steady-closed`, `con-hotspot-closed`: the app at home closed for 60 s | back by itself 2.5 and 2.8 s after it opened. The rows count as failed: the device heard "The line to the other computer broke", not "The app on the computer at home was closed" |

- The first `con-steady-stop` and `con-hotspot-stop` failed on 1 to 15 packets after the end. The later runs leave out the system's own ICMP answers ("nobody listens here"), and then there are none. That those packets were ICMP is concluded from this, not seen one by one.
- **Open, stopped and called again at a hotspot:** the home's log shows its search, 35 s long and at most one a minute for one address, running for the stopped call while the new ones come and go. The limits are a guard of far-road-2, so nothing was changed here.
- **Open, the home closing:** the server says "closing" and drops the line in the same moment, so the word doesn't get out. The device tries on, as it should. Sharing switched off by hand is told all the same, by the note.
- Seen once in a test: a home that shares again and removes a device in the same second doesn't get the word to it; the device then says that nobody can tell why.

**Tests.** On 090b1cbb9: the link 259 passed, 0 failed, 5 ignored; the connector 2 passed. The page's own tests (remote-ui, home-ui, relink, link): 51 passed, 0 failed. Later commits change only the lab's scripts. The connector's run on the pretend radio, both roads, with the road switched off: **107 right, 2 failed, both in `sound`** ("paired by the code", and no beep heard at 120 ms). A merge check began at 09:56 UTC in the middle of that run; whether that is the cause isn't known until it is run again, and the rows after `sound` haven't run. The whole web folder hasn't been run.
**Broken copies** (`broken.py` of this job, on 70cf56e56): the page's 6 guards were each caught by a test. **The 15 in Rust haven't run,** as a merge check held the computer: `~/.cache/tmp/far-road-3/rest.sh` runs them and the connector's run, about 20 minutes. It needs the build folder of far-road.
**Not covered:** the app's window was compiled (`cargo check`), not opened; Windows was neither compiled nor run; the page wasn't looked at in a browser.
**Choices to look at:** the VPN tick is also shown while it is on and no VPN is seen, so that it can be taken off again; a sentence, not a disabled tick, for a device paired before; the five minutes.
**What will meet `pair-near-2`:** in `remote.rs` the choice of the two doors in `serve` (now written so that master's rule test holds beside the line from away), `address()` (its first half is now `sent_from()`), the `name` step and the end of `pair()`; in `near.rs` the new `vpn` beside `way_out`; in `remote-ui.js` `codeText`; in `remote-ui.test.js` the list of ids.

## After a gap, open routers, a stopped call (far-road-4, 29 Dec 2026)
Branch `far-road-4` from `far-road-3` at dac0bbe7c. `FAR` and `MANY` stay false. No radio and no real network. The rows ran one at a time, most of them beside a merge check (load 8 to 29 on 8 CPUs), on 756203d12 unless a line says otherwise; no stray in any. The last commit of the code, 8622f2884, moves one question from `many.rs` to `device.rs` and mends new tests; its own rows are in Next 1.

| What | Before | Now |
|---|---|---|
| `hotspot-gap`, `-tunnel`: 20 s without network | 33 to 34 s in the middle, 65.7 at worst | 6 of 6 back, 8.1 to 26.3 s, 12.2 in the middle (`hotspot-moves` before: 14.2, 46.0) |
| `hotspot-open` | 1 of 5 | 4 of 4, after 7.4 to 11.0 s |
| `con-hotspot-stop`: stopped three times, then a call | no line in 100 s, twice | a line after 7.2 s, 1 row |
| `con-hotspot-closed`: the app at home closes | "The line to the other computer broke" | "The app on the computer at home was closed", back 5.0 s after it opened, 1 row |
| `hotspot-idle` (afe5b4265): an hour on which nobody says anything | not known | the line held; the device sent 123 kB and got 162 kB, the call included |

- **After a gap** (`device.rs`): when nodes that were asked kept silent for 4 s and then one answers, the lookup library starts anew, once a call, and the call's time counts from there. So such a call may last up to twice as long as a plain one. An empty walk no longer replaces the nodes known before.
- **A stopped call, the real cause:** the home's search was not it. The stopped call had read the home's note and kept its number, but not the address in it; the next one asked only for a newer note, found none, and never opened its many ports. The same would have met any device whose first call failed, until the home's next note, up to an hour later. Now the first question of a call takes the same note again (`Lookup::latest`), for its address only: a last word ("off", "cut") is still taken once. The takeover asked for is in too: a call that names none of the ports named before gets what is left of the running search, with no word and no second more (`Search::take_over`).
- **`hotspot-open`, the cause:** one full word from the device to such a router takes the home's port. The router then gives the home another port, and gives that same one to every later word of the home's, so the whole search is lost (1,109 words in one row, all from one wrong port). Now the device's first words end after three routers, and one more socket asks the home's port for a second: a router that answers "nobody listens here" gets short words only; else full ones follow. **Not known:** how many routers a real phone network has before it changes the port. With more than three, the search works from the second second on, except where the home's router is an open one.
- **What a call costs** (`WALKS=1`, `app/link/lab/walks.py`): on the old code a call made three walks (the library's own, the home's place, the call's place) and left its note, 158.8 kB out and 337.5 in for three calls. With 16 first nodes in place of all known and the watch over the home's place only for a call that lasts, 135.4 and 308.7 for three calls that took longer (one 17.4 s). The library sends a ping with every question: 16 of the 59 kB out and 16 of the 119 kB in of a first call. The 84 kB of the earlier try isn't reached. What would save most is a call that reads the home's note only when its last address stays silent, at the price of some 12 s more when the home's address has changed: not done, a choice to make.
- **The app closing** (`Home::stop`): lines have up to 0.7 s to get the link's last word out. Sharing off waits for nothing.
- **Windows:** the workflow `windows-app` built the app at ae3859002 and dac0bbe7c with success, so the Windows half of `near.rs`, unchanged here, compiles. It has not run.

### New rows for the security table
| Row | Guard | Test |
|---|---|---|
| An old note played again | the same number gives an address only, never a last word; a lower one nothing | `a_note_read_by_a_call_that_ended_still_counts` (the lookup's half) |
| A paired device that calls again and again to be searched for longer | the words and the 35 s stay those of the first search | `another_call_takes_the_search_over_and_gets_no_word_more` |
| The tick round a VPN goes off and the disk is full | the lines past the VPN end all the same | `the_tick_round_goes_off_on_a_full_disk_too` |
| A link that never ends holds the closing app | 0.7 s at most | `a_link_that_never_ends_doesnt_hold_the_app_open` |

The wait for the old line has its test: `the_old_line_is_gone_before_the_new_one_carries_anything` now counts the lines when the new one is handed over. That each new test fails without its guard is not shown yet (`broken.py`, Next 1).
**Tests** on 8622f2884's code, the parts of `far::` this job touched: 28 passed, **1 failed: `nothing_else_opens_a_socket`**. It lists every place that may open or connect a socket, and `many.rs` now has one `.connect(`, on a socket that `gate::socket` made with its `Allowed`: only a connected socket hears "nobody listens here". The test is left as it is. If the reviewer agrees, `"many.rs .connect("` goes into its list, after `"lookup.rs lookup_host"`.

## The one-time text: the first test from away (away-test, 29 Dec 2026)
Branch `away-test` from `far-road-3` at dac0bbe7c, `pair-near-2` (2fce6c1e3) merged in. No real radio and no real network. In every ordinary build `FAR` and `MANY` stay false.
- **The merge** (e755b2db8) met in `near.rs` (`keep_to` beside `beside`), `remote.rs` (the seat, `address()`), `remote_tests.rs` and `remote-ui.test.js`; both sides kept. The line from away comes from 127.0.0.1, which isn't near in a program, so it would have taken a stranger's seat: `serve` now leaves it out (`the_line_from_away_needs_no_strangers_seat`).
- **The feature** (a028b20ee). `away-test` is in the two crates `link` and `connector`, not in `app/Cargo.toml` as the design said: the app with its window refuses to compile with it, and so does a build without debug assertions. Such a build opens only `/dev/pts/` (links are followed first). `the_test_from_away_stays_out_of_every_program` reads the workflows, `tools/` and the manifests; the Windows workflow and `build-app-portable.sh` fail on the mark in a finished program (neither was run).
- **The text** (`far/once.rs`): 112 letters; version, the home's pin, a secret, the public half of an X25519 key, a checksum, and one bit more than the design: whether home searches for ports, so that the device opens its many. The private half stays in memory and is wiped at the text's death: used, 15 minutes by the clock or the timer, or the program's end. A call carries the device's certificate, sealed to that key; only a certificate so named gets a line, and on that line nothing runs but the pairing. The first device that confirms has it; another hears "used". `near.rs` and the 8 digits don't know it.
- **Two searches, not one:** after the pairing the device calls again with its own secret. That is the ordinary way, with Remove and Cut them off as they are; it costs a second search.
- **The home's end:** `connector/tests/away_test.py` plays the radio and runs `openpmr-away-home`. It uses a folder of its own, not the app's as the design said, since an ordinary app can do nothing with such a pairing yet. `--round` and `--search` are off at first; `--again` lets the device of the run before call without a text. The new device may listen, tune and stop.
- **The device's end:** the connector takes the text as `code`, with an empty `address`. It tries one text for 15 minutes at the most.

**The lab** (rows `once-*`, both real ends, on a028b20ee; two at a time, load about 28 to 33 on 8 CPUs). Both ends began with the lookup network's names. Seconds are the device's, from its start; no stray in any row. In each line the device tuned the pretended radio, home said so, a sending was refused, and the sound arrived.

| Row | Paired | A line | Then |
|---|---|---|---|
| `once-steady` | 7.9 | 15.6 | |
| `once-hotspot`, twice | 10.3, 13.9 | 18.9, 22.3 | |
| `once-vpn-hotspot`, 3 times | 11.3, 14.4, 14.3 | 19.3, 29.1, 22.0 | round the VPN each time |
| `once-hotspot-moves` | 16.2 | 26.7 | two moves: back after 15.0 and 8.7 |
| `once-hotspot-again` | 12.4 | 24.7 | both programs started again, no text: 8.4 |
| `once-steady-late` | never | | told "no longer holds" after 0.1 |
| `once-steady-twice` | 4.1 | 11.4 | **failed:** the second device heard nothing in 60 s |

- **`once-steady-twice`, mended in 7cdeb1776, the mend not run yet.** That device called before the home's first note was out ("not ready" in its log), and the word "used" went out once and never again. The library refuses a note while one for the same place is on its way (read, not seen in a log). The last word now goes out up to 5 times, a second apart, for "off", "cut" and "removed" too. The row passed once on the build before.
- **Sound:** 220 to 251 pieces in 5 s in most lines; 145 and 138 in the first seconds of two hotspot lines. Why isn't known.

**Tests.** The link with the feature, on a028b20ee: 273 passed, 4 failed, 5 ignored, at that load: `both_keys_are_pinned`, `a_stop_ends_every_phase_at_once`, `asking_for_sound_again_and_again_is_slowed` and the new seat test. The four passed 3 times out of 3 on the same program, two tests at a time. The page's `remote-ui` tests: 15 passed.
**Not run, as a merge check held the computer from 10:52 UTC: the ordinary build and its tests on any commit of this branch, everything on 7cdeb1776, the broken copies, the app's `cargo check`, `connector/tests/run.py`.** `~/.cache/tmp/away-test/final.sh` does all of it, a line for each result.
**Not known:** whether the connector builds on the tablet; whether `near.rs` finds this computer's real card (`--round` says so in its first seconds).
**To look at:** `nothing_turns_the_rule_off` said that no build option may exist at all. It now names the one there is and still fails on any other; three tests that hold only while the road is off are left out of the feature's own run. If the line breaks between the device's "I have it" and the home's "done", the device counts itself as paired and may need a new text.

## Next
1. `~/.cache/tmp/far-road-4/rest.sh` runs by itself, waiting for each merge check: all tests of the link and the connector on the last commit, 50 or so rows on it (`r5.log`), the broken copies (`broken.log`), the sizes (`rest.log`). Its figures go here.
2. The one line in `far_tests.rs` above.
3. `reach.rs`: after five tries without a line the lookup network is asked every 5 minutes only. After a long stretch without network a truck may then wait up to 5 minutes. A try in which no node answered (`No::Lookup`) costs no received data and should not count. Not changed: `away-test` works beside it.
4. The choice about the cost, above. The Windows half of `near.rs` run on a real VPN.
5. IPv6. The manual, once `FAR` may be true.
6. The security review, with `cargo audit`. `FAR` stays false until then, `MANY` until the owner's yes to Q223.
