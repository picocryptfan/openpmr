# The test from away: one text, one device, and the real radio at home
29 Dec 2026, branch `away-test`, draft #507. A debug build with the feature `away-test`; no program that anybody is given has any of it. The road itself is in `far-road.md`.

## The five real runs of 29 December
On de827de1d, before the join below. Home was the computer at home with a pretended radio; the tablet was away from it. Times are from the start of the tablet's program.

| Run | The tablet's network | Paired | A line | There and back | Tuning | 20 s of sound |
|---|---|---|---|---|---|---|
| 1, home through its VPN | house Wi-Fi | no | no, 12 calls | | | |
| 2, round the VPN | house Wi-Fi | 8.4 s | 18.6 s | 42 ms | 0.14 s | longest gap 0.03 s, 20 beeps, none missing |
| 3, again, no text | house Wi-Fi | | 7.0 s | 42 ms | 0.16 s | 0.05 s, 19 beeps, none missing |
| 4, with the port search | phone's hotspot | 18.4 s | 32.5 s | 65 ms | 0.19 s | 0.02 s, 20 beeps, none missing |
| 5, again, no text | phone's hotspot | | 5.9 s | 61 ms | 0.15 s | 0.02 s, 20 beeps, none missing |

Not tried on real networks: a move from one to the other, 20 s without one, a Windows home, the real radio.

## A. The join with far-road-6 (d8220f545)
A merge of 861fb1d62; six files in conflict. What each side needed is kept:
- **The book:** every change begins with what is on disk (`far-road-6`), and a text's pair stays in memory alone (`away-test`), so it is put back after each reading (`a_text_pairs_one_device...`).
- **A place for each day** holds for the text too. A text made before midnight UTC is found after it: the lab's row `once-steady-midnight`.
- **A dead text** says its last word, and then the lookup library may end (`the_lookup_library_stays_until_every_last_word_is_out`, from `far-road-6`).
- **A text's call** goes through the same weighing as every call (`weigh_by`): one that can't be written down opens nothing.
- The list of what opens or sends on a socket is `far-road-6`'s longer one, with `away-test`'s check of the socket in `many.rs`.

`far-road-6`'s tests all run in the joined build. Its own lab, before the join: 39 rows right and one not, `both-open.3`: no line in 40 s, with 2 of 3 of that row right. Why isn't known.

## B. The real radio at home (6c1f3b0ef, 433256ec0, f66aeb30d, 6b66ec425)
433256ec0 does not compile; f66aeb30d mends it. After the security review of the text (its report is local). `app/link/src/real.rs`, started by `away_test.py --again --real PORT`:

| Guard | Test | Its broken copy |
|---|---|---|
| Never with a text; one device on the list; 6 hours at most unless `--hours N` says otherwise (0: until it is stopped), held in the program itself; only a folder that `away_test.py` made | `a_run_begins_only_as_agreed`, lab `once-steady-real` | four |
| TX lock (row 16553) read as on before anything is shared | `a_real_radio_is_opened_only_with_its_tx_lock_on` | one |
| CW beacon, APRS beacon, KISS TNC, VOX and PTT by USB RTS read as off; a value that the radio says doesn't hold is none | `a_real_radio_that_may_send_by_itself_is_refused` | one |
| The lock read every 2 s: off, or unread for 5 s, ends the lines and the program | `a_tx_lock_that_goes_off_or_silent_ends_the_run` | two |
| The radio's end is the program's | `a_real_radio_that_goes_ends_the_run` | one |
| Before the port each frame is looked at once more: only what a paired device may send, and the question for a row | `nothing_that_sends_or_stores_reaches_a_real_radio` | one |
| `road::cable`, the connector's way, opens no real port | `this_build_opens_no_real_radio` | one |

No real port was opened. A tune from away moves the transmit frequency with it, as on every radio of ours.

## The text, after its review
- **One device a text:** a test whose list is slow, so that the second device confirms while the first is being put on it (`while_one_device_is_put_on_the_list_no_other_gets_on_it`).
- **A list that takes over 10 s:** the text is used up all the same (`a_device_that_gets_on_the_list_late_has_used_the_text_up`).

## Checks
- **The link with the feature:** on f66aeb30d 324 passed, 0 failed, 6 ignored. On 6b66ec425, which changes only the run's length, 322 passed and 2 failed, `a_call_that_names_one_address_three_times_gets_no_more_words` and `two_addresses_in_turn_each_get_their_rest`. Two check runs were at work side by side then, by a mistake of this job. Each of the two passed 3 of 3 alone, with the same program. The whole suite wasn't run again on it.
- **The lab on f66aeb30d,** two rows at a time: 12 of 12 right, no stray. `once-steady`, `-twice`, `-late`, `-again`, `-real`, `-midnight`; the hotspot's `once-hotspot`, `-moves`, `-gap`, `once-vpn-hotspot`; `both-open`, `hotspot-open`. On 6b66ec425: `once-steady-real`, 28 of 28 points.
- **Begun on 6b66ec425, no result yet when this was written:** the lab once more, the ordinary build's tests, the broken copies (the column above says how many there are, not that they were caught), the app's check.

## C. The join with far-road-7 (ae12ec819, 3d84f9169, and the third security review's mends, df710f958)
- **"Stay reachable from away" and a run's length:** `openpmr-away-home` sets that time anew at each start, the shortest choice that is longer than the run (`real::stays`), so it never ends before the run does. The folder is the test's alone, so the program's end still ends everything. Without it a folder of an older build let nobody in.
- **A text** has its quarter of an hour, whatever that time says; the device it lets in begins the time as a tick does.
- **The port search** stays an option of the test's command here (`--search`). In the finished app it goes with the line.
- **A text that isn't whole** is said to be so once, in the `note` before the end.
- **What was tried,** a line each, is in `remote-far-tries.txt` in both ends' folders: no address, key or text in it.
- **The real radio's safeguards:** `real.rs` gained `stays` and lost nothing. All of the tests in B's table passed on 3d84f9169.
- **The third review** (findings 1 to 4; its report is local). Its one conflict was in `Pace::reach`: a home without an address goes on trying too. Finding 5, a clock set back again and again, is another job's.

**An older pairing goes on.** Lab, a pair made by fda4be076 (home) and 6543633b4 (device), then both programs started again with the same folders:

| Then new | Fixed port | Hotspot |
|---|---|---|
| Both ends | 5.9 s | 14.7 s |
| Home alone | 5.9 s | 6.0 s |
| The device alone | 5.7 s | 8.1 s |

(The time from the device's start to its line, no text. One run each, no stray packet.) The real radio's row with that old pair and both ends new: 28 of 28 points, a line after 4.1 s. A text made by one build and used by the other: not run yet. The new side was df710f958 at home and b397ef664 on the device.

## Checks of C
- **The link with the feature,** on 3d84f9169: 337 passed, 0 failed, 6 ignored. Not run yet with the third review's mends.
- **A crash in the owner's run at home** (fda4be076, after 16:49 UTC on 29 Dec): `far/port.rs`, `Meet::next`, "attempt to add with overflow". The count of a lookup node's unanswered questions was a `u8`, and its 256th in a row ended the home's task for that device. By reading, the program goes on and nobody gets in until it is started again. A release build would have counted on from 0. `far-road-7` has the same line. Mended with `saturating_add`; test `a_node_that_is_silent_for_hours_ends_nothing`, not run yet.
- **Waiting for a merge check to end:** all of the link's tests on the last commit, with and without the feature; the broken copies; the lab's 13 rows on the last build; `run.py` with the feature, `home_closes` and `home_ends` first; the app's check; the folder that `pack.sh` makes.

## Next
1. The checks that wait, and mend what they show.
2. The mend of `Meet::next` in `far-road-7` too, or the join of this branch's commit.
3. **What changes in the run's steps at home:** the commit and the program's path, in "The program" and in the script that starts home again. "Both ends must be of this commit" no longer holds: a pair made by fda4be076 and 6543633b4 goes on, so the folders stay and no new text is needed. Nothing is to be ticked or set: each start begins the time to stay reachable. When a line doesn't come, `remote-far-tries.txt` in the home's folder says why, and it is deleted with that folder.
4. **What changes for the device's end:** the commit; the same folder as before, with an empty `code`; no `road` with way "home" after the pairing any more; no `state` before the radio is there, and one with hz 0 when it has gone; "That text isn't whole" comes as a `note` alone; `remote-far-tries.txt` in its folder may be sent, but it holds the hours of the last 50 tries. `connector.json` names what is reached on the internet, so Dashboard asks its person again.
