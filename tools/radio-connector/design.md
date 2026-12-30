# Radio connectors for Dashboard, draft 2

Dashboard is an offline map, weather and radio program for a tablet. A **connector** is a small program that lets it use one kind of radio. It can be written in any language, and it needs no library. This page is all you need to write one; `example/` is a working one for a made-up radio (283 lines of Python, its page beside it), `hamlib/` is one for the radios Hamlib knows, and `check.py` tells you what yours gets wrong. Start with a copy of `example/`, run `python3 check.py your-folder`, and add `--send` once your radio has a dummy load; `--listen-only` is for a real radio with an antenna. `tests/` holds how these three were tried, and `builds-and-doubts.md` what isn't settled.

Written 28 Dec 2026; draft 2 the same day, after Dashboard's side had read draft 1, and with what both sides settled while building it. The two connectors here and the checker speak it, and so does OpenPMR's own (`app/connector`). Dashboard's side has built its runner and its Radio page and tried both with them.

## How it runs
- A connector is a folder in `~/.local/share/radio-connectors/` (or `/usr/share/radio-connectors/` for packages; your own copy wins) with a `connector.json` in it.
- Dashboard starts it with the folder as working directory. They talk over the program's standard input and output: one message a line, each a JSON object with a `type`, in UTF-8, 65,536 bytes at most. Standard error is for your own notes; Dashboard keeps the last 200 lines and shows them when something is wrong.
- Dashboard asks before it starts a connector for the first time, and asks again when `run` or `internet` in its `connector.json` has changed. Opening a radio's cable is not harmless: some radios start sending when a program opens their port.
- One running program is one radio. With two radios on Hamlib, Dashboard runs the connector twice, with other settings. One that crashes doesn't take the other along.
- Dashboard starts it, watches it with a `ping` every 5 seconds (every second while the radio sends), and stops it. No answer for 10 seconds (2 while sending) and it is killed and started again after 1, 2, 5, 10, then 30 seconds. After five crashes in ten minutes Dashboard stops trying, and shows the last note and a "Try again" button; so the 30 seconds only come when crashes are further apart.
- A radio can take many seconds to open or to answer. Answer `hello`, `ping` and `stop` meanwhile, from another thread than the one that waits for the radio.
- Dashboard kills only the program it started, not the ones that program started. So a guard of yours (see Sending, 5) lives on for a moment and can do its work.
- When its input ends or `bye` comes, the connector stops any sending of its own, lets go of the cable and ends within 4 seconds.
- **While you are `busy`,** Dashboard asks the person, with your `why`, before Disconnect and before it closes, restarts or updates itself, and it holds off the computer's sleep. With `interrupt` false it doesn't kill you 4 seconds after `bye`. The `ping` rule stays: no answer for 10 seconds and you are killed. `busy` is over when you say `on` false, when your program has ended, or 30 seconds after you last said it, so one that hangs holds up nobody.
- **A flash that has begun is finished, even when the input ends.** Otherwise a connector ends within 4 seconds of `bye` or the end of its input. The one exception is writing the radio's own firmware: from the erase on, the connector finishes that first, sends nothing else, and ends, 10 minutes later at the most. Meanwhile it holds the cable, and a second connector says so in its `why`. A dead battery or a pulled cable can still stop it, so there must be a way back that needs neither Dashboard nor this connector.
- It ends with 0 only when it is over on purpose, and says why in a `note` if nobody asked for the end. A `note` and then an end with 0 means the end was meant: Dashboard shows the note, waits for "Try again", and never starts it again by itself. Any other end, by a signal too, means a fault, and Dashboard starts it again.
- Every waiting time on both sides comes from a clock that stands still while the computer is suspended (`CLOCK_MONOTONIC`; Python's `time.monotonic()`), or every connector would count as dead after waking up. Before a suspend Dashboard sends `stop` to every radio and waits for `sending: false`: a guard program sleeps too, and couldn't end anything.

| Turned down | Why |
|---|---|
| A port on the computer (TCP, WebSocket) | Web pages can reach it. A token would close that hole, and one mistake would open it again. |
| D-Bus, or a socket file | Any other program could ask for sending, and Android has no D-Bus. |
| A Python class inside Dashboard | One language only, and a crash takes the map down. |
| Binary messages | Sound at 48 kHz is 128 kB/s as text in JSON, which a pipe carries easily. Text can be read and typed by hand. |
| An SDR's whole raw signal | Millions of samples a second are too many for text lines. `iq` carries up to about 200,000; above that a connector gives sound, spectrum and finished messages; Dashboard's own SDR receivers stay built in. |

`connector.json`:

```json
{"name": "Made-up radio", "about": "One sentence for the list.", "speaks": [1], "run": ["python3", "-I", "connector.py"],
 "settings": [{"id": "address", "name": "Address of rigctld", "kind": "text", "default": "127.0.0.1:4532"}],
 "listen": ["--listen-only"], "page": {"name": "Clock", "file": "page/clock.html"}, "internet": [], "licence": "GPL-3.0-or-later"}
```

A setting's `kind` is text, number, switch or choice (with a list `choices`). Dashboard draws them and hands the values over in `hello`, as `{"address": "127.0.0.1:4532"}`: a text, a number, true or false. A text may carry `"suggest": "serial-ports"` or `"suggest": "hamlib-radios"`: Dashboard then offers this computer's ports, or Hamlib's list. A word it doesn't know there is left aside. `page` may be left out, and `internet` too. `internet` binds only your page; nothing holds your program to it, so name what the program uses as well. `listen` may be left out: these words are added to `run` when the radio is only to be listened to. The connector then has no `send` in `can`, and makes sure in one place, next to the radio, that nothing which starts a sending gets through, whatever it is told. `check.py` wants `name`, `about`, `speaks` and `run`, and with `--listen-only` also `listen`.

## Messages
The start of a talk, `>` from Dashboard and `<` from the connector (the marks aren't sent, and `...` stands for more of the same):

```
> {"type": "hello", "id": 1, "speaks": 1, "program": "Dashboard", "settings": {}, "language": "en", "units": ["km", "ft", "nm"], "folder": "/a/place/of/your/own"}
< {"type": "done", "id": 1}
< {"type": "radio", "name": "Made-up radio", "maker": "Nobody", "can": ["tune", "meter", "send"], "modes": ["USB", "FM"], "hears": [[100000, 30000000]], "sends": [[7000000, 7300000]]}
< {"type": "state", "at": 1798484400.2, "hz": 7100000, "mode": "USB", "sending": false}
> {"type": "want", "id": 2, "list": ["meter"]}
< {"type": "done", "id": 2}
< {"type": "meter", "n": 0, "at": 1798484401.0, "dbm": -95.5}
> {"type": "tune", "id": 3, "hz": 7120000, "mode": "USB"}
< {"type": "state", "at": 1798484402.7, "hz": 7120000, "mode": "USB", "sending": false, "moved_by": "dashboard"}
< {"type": "done", "id": 3}
```

An `id` is a whole number. A message from Dashboard with an `id` gets exactly one answer with the same `id`: `done`, or `refused` with a `why` that is shown to the person as it is. "The radio is sending, so it stays where it is." is a good one; "error 7" is not. What you don't know, you refuse if it has an `id` and skip if it hasn't. A field you don't know, you skip. Your own messages have no `id`, but for those two. Whether the `state` or the `done` comes first doesn't matter. Frequencies are in whole Hz, times in seconds since 1970 (UTC), with a fraction where it matters.

From Dashboard:

| type | fields | what you do |
|---|---|---|
| `hello` | speaks, program, settings, language, units, folder | `speaks` is one of the numbers in your `connector.json`. Answer at once, then send `radio` and `state`; if the radio takes its time, they come when it is there. `units` is a list of words: `km` or `mi`, `m` or `ft`, and `nm` when the sea has units of its own (nautical miles and knots); skip a word you don't know. `folder` is a place of your own for what you want to keep: Dashboard makes it, only this user can read it, and it stays when the connector is updated. There is one for each connector, so two radios on the same connector share it: put the radio's name or `serial` into the names of your files. It is missing when the connector runs on another computer. When the language or the units change, `hello` comes again, and `want` after it. Answer as the first time, and leave everything else as it is: the cable, the frequency, the controls, a sending that is going on. |
| `tune` | hz, mode, width, centre | Only `hz` is always there. `mode` is one of the radio's `modes`; `width` is the filter in Hz, and without it the radio's usual one. If your radio rounds the frequency, let `state` say where it is. `centre` is where the middle of the spectrum should be, so the picture stays still at a tap. If you can't move it on its own, tune anyway; each `spectrum` says where its middle is. Mode first, then frequency: some radios move when the mode changes. Read both back from the radio (Hamlib repeats what it was told for a second). `state` must show the new frequency within 3 seconds; near counts, 500 Hz under 30 MHz and 5 kHz above. All of it or nothing: a refusal leaves the radio where it was. Refuse while the radio sends. |
| `set` | control, value | The `id` of one of the controls you listed, and its new value. |
| `want` | list | The streams Dashboard wants from now on, always the whole list. Send no others. Each is a word, or an object with wishes: `{"stream": "spectrum", "span": 2400000, "points": 940, "per_second": 10}`, `{"stream": "sound", "flat": true}`. Give the nearest you can; the stream itself says what it is. If you refuse a list (see `flat`), nothing changes: what ran goes on. A list with only `heard` means the screen is off: do as little as you can, and keep reporting what is heard, if you can. With an empty list you send no stream at all, only what comes by itself: `radio`, `state`, `note` and `page`. |
| `send`, `stop` | press, on; nothing | See Sending. `stop` counts in any state, also before `hello`. |
| `position`, `time` | lat, lon, at, accuracy_m, origin; at, accuracy_s, origin | Give it to the radio, unless `origin` is your own. |
| `log` | count, part, of, contacts; or count, add; or contacts, off | Only with `takes-log` in `can`. See The logbook. |
| `page` | data, press, down; or press, down; or shown | Three kinds: what your own page sends (`data`), with the last touch in it; a finger went down or up in the page, or is still down (every 250 ms); the page came up (`shown` true) or went away. See Pages. |
| `ping`, `bye` | | Answer; end. |

From the connector:

| type | fields |
|---|---|
| `radio` | name, maker, `can`, modes, hears, sends (lists of [lowest, highest] in Hz), controls, shares (a list of addresses), serial. Again whenever it changes. Leave out what you don't know or haven't got, but for name and `can`; with `tune` there must be modes, and with `send` there must be sends. Know the radio's true frequency before you say `send` here, and let `state` follow at once: a press may come right after, and it must neither be turned down for a frequency of 0 nor go out on a wrong one. No radio: name null and `why`, and again with its name when it is there. |
| `state` | at, hz, mode, width, sending, sends_on, by (who started it, in words for the person), ended, moved_by, used_at, controls (`{"power": 5}`). `sends_on` is where a press goes out, in Hz, only while that isn't `hz`: with split, XIT or a repeater's shift. Show it beside Hold to talk. At every change, whoever made it, the radio's own knob too. at, hz, mode and sending are always there, and `by` while it sends. Without a radio a `state` is only the answer to `stop`; its hz and mode mean nothing then: 0 and "", or what they last were. |
| `meter` | any of dbm, over_s9_db, watts, swr |
| `spectrum` | n, at, hz (the middle, which needn't be the tuned frequency), span, low, step, points: base64, one byte a point, level = low + step x byte in dBm. `low` and `step` hold from row to row as long as they can. OpenPMR gives as many points as were asked for, 8 to 4096, up to 15 rows a second, and with `span` (500 Hz up) and `hz`, its middle, that part of the 48 kHz as finely as its own page. With an older radio, an older app at home, or while the radio sends, the row has 512 points or fewer over the whole span: read `hz`, `span` and the number of points in each row, never from what you asked |
| `sound` | n, at, rate, flat, data: base64, 16-bit, one channel, low byte first |
| `iq` | n, at, hz (the middle), rate, data: base64, 16-bit, I and Q in turn, low byte first. Only for radios up to about 200,000 samples a second. |
| `supply` | volts, percent, charging |
| `position`, `time` | lat, lon, at, accuracy_m, origin; at, accuracy_s, origin. Only what the radio's own GPS measured. |
| `heard` | what (station, ship, aircraft, object, weather, distress, text), by, at, certain, and what is known of: key, name, from, to, text, hz, lat, lon, place, course, speed_kn, test, nmea |
| `page`, `note` | data; text (one sentence for the person) |
| `busy` | on, why, interrupt, part. Something runs that shouldn't be cut off. `why` is one sentence for the person, `part` how far it is (0 to 1), if you know. `interrupt` false: cutting it off does harm, as with a radio's firmware half written. While it is on, say it again at least every 5 seconds. |
| `road` | way ("home", "away" or null), state ("looking", "there", "still", "none"), at, most, again, text (one sentence for the person). How a connector gets to a radio on another computer, when it knows more than one way: see "Two ways to a radio at home". |

- `n` counts the messages of one stream up by one, and it counts the ones you had to drop. A hole in `n` is a gap, and Dashboard shows it as one when it rewinds. It starts at 0 when a `want` starts the stream, and again when a `want` gives it other wishes than before; a stream that stays as it was in the new list goes on counting. A message with the old wishes may still be on its way then. Dashboard takes any number that isn't higher than the last one for a new start, also when message 0 itself was dropped.
- `at` is the time of the first sample or of the row, not of the sending. `n` is a must in `spectrum`, `sound` and `iq` only, and `at` in these three and in `position`, `time` and `state`. A `heard` without `at` counts as heard now.
- A message has 65,536 bytes at most, so `iq` at 200,000 samples a second comes in about 17 messages a second.
- When Dashboard reads too slowly, drop `spectrum`, `sound`, `iq` and `meter`, never `heard`: that may be a distress call.
- `flat` sound comes straight from the FM detector: no squelch, no de-emphasis, nothing under 24,000 samples a second. Decoders for ships and APRS need it. Say `flat` in `can` if you have it, and `flat: true` in each such `sound`; without it such a wish is `refused`, never met with ordinary sound.
- `moved_by` is who last changed the frequency or the mode: `dashboard`, `radio` (its own knob or keys) or `program` (another program). `used_at` is when a person last touched the radio itself, any key or knob. A touch in Dashboard or in your page isn't one. Leave out what your radio can't tell: Dashboard then treats every move that wasn't its own as a person's.
- `ended` comes with each `sending: false` once something was sent, and says how the last one ended. Before the first one, leave it out.

| ended | when |
|---|---|
| `released` | The finger was lifted, or whoever else was sending let go. |
| `done` | A message was sent to its end. |
| `no-repeat` | No repeat for a second, or no word from Dashboard. |
| `stop` | A `stop` came. |
| `radio` | The radio ended it by itself: a protection, a key on it, or a reason it doesn't tell. |
| `timer` | The transmit timer ran out, if you can tell. |

`can` holds the words that apply: tune, centre, send, flat, takes-position, takes-time, takes-log, meter, spectrum, sound, iq, supply, position, time, heard. The last eight are the streams `want` can ask for. takes-log is for a radio that marks the stations already in the log. Dashboard makes the page from this list and nothing else. It never looks at the name to decide what to show. Leave a word out while you aren't sure of it: the person sees nothing missing, and a word too many is a key that does nothing.

`modes` are the radio's own names. Where one of Hamlib's fits (LSB, USB, CW, AM, FM, WFM, RTTY, PKTLSB, PKTUSB), use that, so that a tap in Dashboard's frequency lists finds it. Some radios have one CW and call it CWR whichever they were told. Then `tune` is `done`, and `state` keeps the name that was asked until somebody chooses another mode. A radio that went to the other sideband hasn't taken the mode: refuse.

A control is `{"id": "power", "name": "Power", "kind": "number", "low": 1, "high": 10, "step": 1, "unit": "W"}`, or a switch, or a choice with `choices`. Turned down: a fixed list of controls (power, squelch, tuner), because every radio has one that isn't in it.

## What was heard, and the map
One message for all of it, with or without a place, because a call without a position is still worth reading.
- `at` is when it was heard, and without it that is now; `by` is how (AIS, APRS, DSC, FT8), and it is always there. The map shows both, with the age. Old marks fade by Dashboard's own rule for each kind.
- `certain` is yes, partly or no; without it, it counts as partly. What says no stays off the map, but a distress call always raises the alarm, whatever it says. Say partly when the reading had errors that were guessed at. `place` says where the position is from: `sent` by the station, the middle of a grid `square`, or a `list` of call signs. The map draws a square as a square, not as a point.
- `what: "distress"` always raises Dashboard's alarm. One that isn't certain says "received with errors, may be wrong" in the same place. It isn't hidden, since a missed call is worse than a false one.
- `test: true` only when that part of the message was read without errors. A doubtful test counts as distress.
- The same `key` moves a mark; an older `at` never moves it back. AIS may come as its raw line in `nmea`, which Dashboard can already read.

## Sending
Only a person's finger starts it, and it ends by itself when any part in between dies.
1. A finger on Dashboard's "Hold to talk" sends `{"type":"send","id":9,"press":4,"on":true}`. `press` goes up with each touch: Dashboard has one counter for every radio and every page, so for you there may be gaps in it. While the finger stays, the same message without `id` comes every 250 ms, from the part of Dashboard that draws the screen, so a frozen screen stops it.
2. A start is a `send` with an `id` and `on` true. Refuse one whose `press` isn't higher than the last one that started something, on the button or in your page, and one while the radio sends already. The connector ends the sending when `on` is false, when `stop` comes, when its input ends, and 1 second after the last repeat. One second rides out a hiccup and is short enough for a mistake.
3. Whenever a sending ends, for whatever reason, `state` says `sending: false` and `ended`, also when nobody sent `stop`. If the finger is still down, Dashboard says so: "Sending stopped. Let go and press again." A press that has ended never sends again. A message without `id` never starts anything. So a program that wakes up late can't key the radio with old messages.
4. `stop` ends whatever is being sent, whoever started it, in any state and any version. Only a key that a person holds on the radio itself may be out of its reach. It is always answered with a `state`. If none says `sending: false` within 1 second, Dashboard kills the connector.
   The words of `by` are part of this: keep them as they are. `this screen` is what a finger or the mouse in Dashboard or in your page started, `the radio itself` what started there, and `the radio at home` what comes over the line. While `by` is `this screen` Dashboard sends `stop` when your page's process ends or a page is loaded anew. After a `stop` it answers any new sending by `this screen`, `this device` or `Dashboard` with `stop` again, until a new touch (a higher `press` with `down` or `on`). With another word there, neither net holds.
5. If the connector is killed, the radio must still go quiet. If your radio doesn't do that when its cable goes quiet, start a second small program that does it (see the guard in `hamlib/`). If you can't promise it, leave `send` out of `can`.
   A logout ends every program at the same moment, your guard too. So the guard gets a session of its own (`start_new_session`), and ignores SIGTERM, SIGINT and SIGHUP while it waits for the connector to end. Block the three before you start it, or one that comes in its first moment still ends it. Without a guard, take SIGTERM like the end of your input: stop the sending, let go of the cable, and end with 143.
   When memory runs out, the system kills a whole systemd unit, whatever sessions its programs have. Dashboard starts each connector in a unit of its own, and your guard needs another: start it with `systemd-run --user --scope --quiet --collect --slice=app.slice --expand-environment=no -- COMMAND`. That turns into the command itself, with the same process number, the same pipes and the same blocked signals, and the unit is gone when the command ends. Let the guard say that it runs before you send anything. Where `systemd-run` isn't there, fails, or hasn't started it after 3 seconds, start the guard as it is. Without `--expand-environment=no`, `systemd-run` may fill in `${NAME}` in the words of the command and turn `$$` into `$`. A systemd older than 254 doesn't know that option and ends at once: try again without it, with no `$` in the words. `hamlib/connector.py` does all this in `start_guard`.
   The bound: nothing is left sending after the time the radio itself guarantees, or after 1 second where it guarantees none. On a computer without systemd, the system may kill the connector and its guard together when memory runs out. Then only the radio's own rule ends the sending, or its transmit timer. The same goes for a cable that is pulled, and for a computer that hangs or loses its power: no program can reach the radio then. Don't leave it to the next start of your connector either, since after a logout nobody starts it. `check.py --send` starts your connector in a unit of its own, as Dashboard does, and tries all four endings: Dashboard goes away, the connector is killed, a logout (every unit is stopped, the guard's too), and memory running out (the connector's unit is killed whole).
   OpenPMR's own connector (`app/connector`) has no guard and needs none, because the radio has a rule of its own. It ends the sending 1 second after the last message that holds it, whatever became of the program, and usually at once when the last program lets go of the cable. After 5 seconds without any message it closes the connection too. No program has to be left for that, so it holds however the connector ends.
6. Never let a full output hold you up: write from a thread of its own, and drop streams, not timers. `check.py` tries this. A longer sending that a tap in your page started has no repeats, so end it when nothing at all has come from Dashboard for 3 seconds: while the radio sends, a `ping` comes every second.
   While it sends, ask the radio as little as you can, since Stop has to wait for the answer that is still on its way.
7. Whenever `sending` is true, Dashboard shows a red Stop in its top strip on every page, for every radio, away from the man-overboard key. With several radios sending, it stops them all.

There is no message to send a text, a tone or a recording, and none that sends later. Voice orders, timers and suggestions in Dashboard never use `send`. Other programs and web pages have no way in at all: the only door is a pipe that Dashboard made itself. A program that already runs under your name could still open the radio's cable, as it can today; no design here prevents that.

The last resort is the radio's own transmit timer. Set it.

## The logbook
The rules by which several copies of a log stay one log are in `radio-connector/logbook.md` of Dashboard's own repository, picocryptfan/dashboard. A radio's page inside Dashboard has no log of its own: only marks, and a key that opens Dashboard's.

**Marks on the page:** `takes-log`, same computer only, in memory only, behind the owner's switch; without it no marks at all (never "new").
- The whole list: `{"type":"log","count":N,"part":1,"of":3,"contacts":[["CALL","20m","FT8","FN03"]]}`: call, band as in ADIF in small letters, mode, grid; "" where unknown; repeats left out. `count` rises with every change of the list.
- One more: `{"type":"log","count":N+1,"add":[["CALL","20m","FT8","FN03"]]}`. `add` can hold more than one contact. After a change or a deletion the whole list comes anew.
- No line is longer than 65,536 bytes with its line end. A list counts once its last part is there; one that is cut off is dropped and the old one stays. A new start of either side begins at part 1.
- Off: `{"type":"log","contacts":[],"off":true}`: forget it.

## Pages of your own
A connector may bring one page. It becomes one tab with the radio's name, and finds its own way around inside: a companion app with six parts brings its own keys for them, in its own room, not on Dashboard's bar.
- Dashboard shows it in a web view of its own from `radio-page://<folder>/`, which reaches that folder and nothing else (the folder of the page's `file`, not the whole connector). Turned down: `file://`, which may read other files, and a small web server, which is a port again.
- `window.radioPage` is there before your scripts run: `send(data)` goes to your connector as a `page` message, whatever `data` is; the `data` of your connector's `page` messages comes to the function you put in `onmessage`; and the one in `onback` is asked first when the back key is used (return true if your page went back a step). Escape and the back key leave the page; all other keys go to it.
- `radioPage.ontalk` is for a page that sends with a key held down: set a function there while it may send, and take it away (null) when it may not. Dashboard then keeps the space bar for itself, if the person turned that on: held for 0.25 s it calls `ontalk(true)`, and `ontalk(false)` at its end, whatever ended it. For your connector it is a finger: a new `press` with `down` true goes out first, `down` true again every 250 ms, `down` false at the end.
- Return true if your page took it. Refuse it while a text field or a list has the focus, and start nothing again under the same hold after a Stop. A page that sets no `ontalk` keeps its space as an ordinary key.
- `radioPage.files` is true where the page may save files (an ordinary download, blob addresses too) and pick them (an ordinary file field); without it, it can do neither.
- A page can't play sound before the first touch in it: start it there.
- The page gets the whole room between the strip on top and the bar below. That changes when the tablet is turned, so it must fit any size. Dashboard sets `data-look` to `day` or `night` and `data-units` to the words of `units` with spaces (`km ft nm`) on the page's root, before it is drawn and at each change. Your own page must be dark at night: people sail and drive with it.
- Beside them Dashboard sets its colours: `--sheet` (the background), `--field`, `--ink`, `--ink2`, `--rule`, `--fill`, `--on-fill`, `--live`, `--caution-ink` and `--alarm-ink`. Use them with a colour of your own as the fallback: `color: var(--ink, #14181a)`.
- Red belongs to alarms, man overboard and Stop. A key that sends isn't red. While something sends, your page may show a red Stop of its own beside the one in the strip; it must end whatever is sent, whoever started it, and be gone when nothing is.
- Keys are at least 52 px high. Bring your own fonts. Draw nothing while the page isn't shown: the browser's own `visibilitychange` tells your scripts when it goes away and when it comes back.
- It may not open windows, leave its folder, use the microphone, camera or position, or draw outside its room. It reaches the internet only at the names in `internet`, which Dashboard shows before you say yes. Files go in and out through Dashboard's own file window.
- **What a page may start.** `press` is the number of the last touch in the page (0 before the first), from the same counter as Hold to talk; `down` says whether the finger is still there. Dashboard sees both itself, so a script can't pretend, and it tells you of a finger before it hands on what the page did with it. For anything that starts sending, a connector may take one start for each `press`, only a higher one than the last that started something, and turn down the rest. It may also take the start of a tapped send, never of a held key, without a new touch, since Enter and the other keys of a keyboard have no number. Then it sees to every end itself: Stop, the page gone, and Dashboard gone or silent each end what the page started. OpenPMR's connector does that, on the computer's own cable.
- **A held key in a page** is a key that sends while the finger is on it. The left button of a mouse is a finger here, with the same words. It may start only while `down` is true, never after the lift, and once for each `press`: a sending that has ended wants a new touch, also in a page that has just opened. A key of the keyboard holds nothing: the space bar has no `press` and no `down`, so it doesn't transmit there. While a finger is down in the page, Dashboard repeats `{"type":"page","press":4,"down":true}` every 250 ms, from the part that draws the screen. One second after the last of these the sending ends with `no-repeat`, as in rule 2 of Sending, whatever the page itself says and though a `ping` still comes; the `press` and `down` beside what the page sends are no such repeat; so a screen that hangs can't hold the radio on. A repeat never starts anything. The sending ends at once when `down` turns false, and when a newer `press` comes, since you can't see the older finger any more.
- **A tap that sends something**, such as "Send this message", should act when the finger leaves the key, so that a person can still slide off it. So it may start while the finger is down or within 0.3 seconds after it was lifted. It isn't held: it goes on when the finger is gone, until it is through or Stop ends it.
- **Everything else a page asks for.** What only shows or changes something you can undo needs no finger. For what can't be undone (deleting a log, say), ask for a `press` that is still down or was lifted less than a second ago.
- When the page goes away (`shown: false`), a held key ends; a longer sending, such as an exchange of messages, may go on, with Stop in the strip. A new touch in the page doesn't end it either.

## What the Radio page looks like
- **No radio.** "No radio is connected." Under it, all connectors that were found, by alphabet, each with its sentence, its `why` ("There is no /dev/ttyUSB0. Plug the radio's cable in, or change the setting."), and a Connect button. One line at the end: how to get or write another.
- **A plain radio through Hamlib.** The frequency, large; a tap opens the keypad. Its own modes as keys, the signal meter if it has one, and Hold to talk at the lower right if it can send. The rest of the page is the frequency list, and a tap there tunes it, mode and all, as it does from the marine and weather pages.
- **A receiver only.** The same head, then spectrum and waterfall across the width, the sound with its volume, and what was heard. Nothing says that it can't send.
- **The PMR-171 with OpenPMR** (free firmware for that radio, with a companion app). The same "Radio" tab as any radio with these abilities, then one tab with its name for the app. Its name stands where every radio's name stands.
- A part that isn't in `can` leaves no gap and no greyed-out key. Without any connector installed Dashboard still looks finished.

## One cable, several programs
- The connector holds the cable from start to end, whatever page is open. So a ship is on the map while you read the forecast.
- For WSJT-X and others, a connector may offer Hamlib's port itself: off until you turn it on, with a second switch for letting them send. It names the address in `shares`, and Dashboard then doesn't take the same port for a second radio. When such a program sends, `by` says so, and Stop ends it.
- Two programs that both want the cable: the first keeps it, and the other says who has it ("The OpenPMR app is using the radio. Close it, and the radio appears here."). Turned down: handing it over by itself, which could cut someone off in the middle of a contact.
- **Hamlib runs on a pipe, not on a port.** `hamlib/` starts Hamlib's `rigctl` itself and talks to it line by line, so no other program on the computer can reach the radio through it. rigctld, by its address, is only for people who want to share a radio, and should listen on this computer alone. Whoever starts a `rigctld` ends it too, with SIGKILL when it doesn't end by itself: once its port has gone it can run at full speed and ignore SIGTERM.

## A radio on another computer
The messages stay the same; only the pipe is longer. How the two computers find and trust each other isn't settled, and is for the programs at both ends, not for the connector. Until it is, such a line is for listening and tuning only. Whoever starts the connector there keeps to this:
- It is started with the words of its `listen`, so it can't send. Its settings come from its own computer (`--settings FILE` in `hamlib/`); those that `hello` brings don't count, and there is no `folder`.
- A line can die without a word, and the pipe stays open. So the connector ends by itself when nothing at all has come in for 15 seconds (`--alone 15` in `hamlib/`), with another number than 0. Dashboard sends a `ping` with an `id` every 5 seconds, and drops the line when no answer comes for 15.
- When somebody else has the radio, it says `radio` with name null and `why`, as at home.
- Nothing but messages goes to its standard output: no greeting, no words of a shell.

### Two ways to a radio at home
A device paired with the app at home may have a second way to it: straight from another network. It is in no program yet; the messages are fixed so that Dashboard can be ready. `road` says how it stands:

> < {"type": "road", "way": "home", "state": "looking", "at": 1798484400.2, "most": 1.5, "text": "Looking for the computer at home on this network."}
> < {"type": "road", "way": "away", "state": "looking", "at": 1798484401.7, "most": 40, "text": "Not found on this network yet. ..."}
> < {"type": "road", "way": "away", "state": "there", "at": 1798484411.0, "text": "Connected from away, straight to the computer at home."}
> < {"type": "road", "way": null, "state": "none", "at": 1798484500.0, "again": 0, "text": "The line to the other computer broke."}

- `looking` lasts `most` seconds at the longest. A count down, or a bar, can run on it.
- `none` with `again`: the next try begins by itself after so many seconds. Without `again` there is none: a `note` and the end follow.
- `radio` with name null carries the same words in `why`, so a program that skips `road` loses nothing.
- A device without that way gets a `road` only for a line that stands still, below.
- `still`: the line is there, but nothing has come over it for 2 seconds. Keep the picture, say that it stands still, and hold nothing back: `there` follows as soon as something comes, or `none` when the line is given up (15 seconds; 2 on the line from away). Sound older than a second and old spectrum rows don't come after it, so `n` of `sound` jumps.

> < {"type": "road", "way": "home", "state": "still", "at": 1798484600.0, "text": "Nothing comes from the computer at home just now. The line stands still."}
> < {"type": "road", "way": "home", "state": "there", "at": 1798484612.3, "text": "The line from the computer at home flows again."}
- `bye`, or the end of standard input, ends a search at once in every state, and nothing goes on calling.

## Several radios at once
No radio has a fixed role. People have one or several, and decide what does what. A radio that is there alone takes every task its `can`, `hears` and antenna allow, receiving included.

Each has its name in a row above the page. Dashboard's "Who does what" list picks one for each task from `can`, `hears` and the antenna you set. Only one press of Hold to talk counts at a time. If people may have two of your radio, `radio` may carry a `serial`, so that Dashboard keeps their settings apart.

## Positions and time
- `origin` names the receiver that measured a position, not the program that passed it on, and it never changes on the way.
- Dashboard never sends a position or a time to the radio whose `origin` it has, and the connector refuses one that comes anyway. If your radio reports a position and you can't tell whether it measured it or was given it, don't send it.
- Without this rule a failed GPS looks like two that agree. What was `heard` about your own station is a mark, never your position.
- Dashboard shows every receiver and how far apart they are. Which one is used, and whether the radio is told, is your choice there.

## Versions
- A version is one whole number, 1 today. New messages and fields don't change it, since both sides skip what they don't know, and new abilities get new words in `can`.
- It goes up only when something old changes its meaning. Dashboard then keeps speaking the old number too, so an old connector goes on working. A new connector lists all it speaks, `[1, 2]`, and Dashboard picks the highest both know in `hello`.
- With none in common, Dashboard says which of the two needs an update. `hello`, `send`, `stop`, `ping` and `bye` never change.

## Android, later
Android doesn't let one app run another's programs from a folder. There a connector is an app with a service; Dashboard finds it by a fixed name, asks once, and hands it two pipes. From there on every line is the same as here, so the connector's own code can stay. Not tried yet.
