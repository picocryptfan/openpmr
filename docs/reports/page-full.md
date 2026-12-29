# Our page inside Dashboard does what the companion app does (29 Dec 2026)
The rule: on a connection of a kind the page may do what the app's own window may on that kind. On the cable that is everything. From away it is `hub::remote_rule`, unchanged, for both. Until part 3 is built and reviewed, nothing the page sends can start a transmission, on either.

## Part 1: what there is
"Reads" and "writes" are messages to the radio. Today every page inside Dashboard has only the paired devices' list, on the cable too. **R** the rule in `page.rs`, **F** Dashboard's file windows (its beta 8, not released yet) and our keys shown again, **N** the internet, **S** starts a sending. Who builds it is us, unless it says Dashboard.

| Page or action in the app | Inside Dashboard on the cable today | Lacks | Part |
|---|---|---|---|
| Radio: frequency, mode, filter, meters, waterfall, volume, squelch | works | | done |
| Radio: watts, RF gain, noise, AGC, A/B, split, RIT, XIT, scan, tuner on or off | hidden | R | 2.1 |
| Radio: transmit key, TUNE | hidden, but for a Stop | S | 3 |
| FT8, FT4, JS8: list | works | | done |
| FT8, FT4, JS8: start decoding, set clock, own call and grid | hidden | R | 2.1 |
| FT8, FT4, JS8: send, answer, JS8's heartbeat and automatic replies | hidden | S | 3 |
| Text modes, Olivia, NBEMS: read. CW: read, Koch trainer | works | | done |
| Text, CW: send, macros, keyer | hidden | S | 3 |
| Pictures (SSTV, WeFax): receive, save | hidden | R, F | 2.1, 2.2 |
| Pictures: send | hidden | S | 3 |
| WSPR: the beacon, on the air for hours | hidden | S | 3 |
| Spots | hidden | N: the names in `internet`, which Dashboard shows before a person says yes | 2.1 |
| Satellites: slots, track | hidden | R; N for new orbits, or a file (F) | 2.1, 2.2 |
| Front panel: the picture of it | hidden | R | 2.1 |
| Front panel: its keys | hidden | S: a key reaches every menu and can start a send | 3 |
| Channels: read | works | | done |
| Channels: change, write, repeater and world lists | hidden | R | 2.1 |
| Channels: CSV and CHIRP in and out, backup, restore | hidden | F | 2.2 |
| Log: write down, change; contest | works, in the web view's store | | done |
| Log: ADIF in and out, the radio's own log | hidden | F, R | 2.2 |
| Radio settings: read, change, search | hidden | R | 2.1 |
| Radio settings: the five rows that let the radio send by itself (`STARTS_TX`) | hidden | S | 3 |
| Radio settings: backup, restore | hidden | F | 2.2 |
| This app: colours, text size | works; dark or light is Dashboard's | | done |
| GPS | hidden | R | 2.1 |
| SWR sweep: show, compare, open a CSV file | hidden | F | 2.1, 2.2 |
| SWR sweep: start one | not in the app either: no message of the radio's starts or reports a sweep | the firmware and the protocol first; S | 3 |
| Encryption keys | hidden | a sealed way past Dashboard, below | own job |
| Update: back up, write, carry on, back to the stock | hidden | the connector's own writer, F, `busy` at Dashboard | 2.3 |
| Update: the USB stick (`stick_list`, `stick_confirm`, `stick_make`), Linux only | hidden | the format question is a window of the app's own, which the connector has not got | after 2.3 |
| Update: GitHub's list of releases | hidden | N | 2.3 |
| Backup of a radio on the stock firmware, and putting it back | hidden | not in the app's window on Linux either: it asks for Web Serial, which that window has not got | own job, for both |
| Connection: choose the port, a radio at home, pairing | Dashboard's settings of the connector do it | | Dashboard has it |
| Other programs (`rigctld_*`): WSJT-X through the app | none | the connector can run the same server; Dashboard then shows `shares` | after 2.3 |
| Share this radio (`remote_*`): let a paired device in | none | the same `Remotes` in the connector. One computer, one home: whichever program has the cable | after 2.3 |

From away nothing is added. What the app lacks there, the page lacks too: settings, writing channels, updates, keys, GPS.

## The way
1. **On the cable the page gets a client of its own at the hub, `Role::Local`, like the app's window.** The hub then finds the answer to each question, ends what a gone client left on, and knows about updates, as it does for the app. Turned down: a second list of settings and messages kept beside the app's, and more of the connector's own routing. Not possible: a second HELLO. The radio's session is one, and a HELLO ends its streams and its control. So the connector still answers HELLO, PING, BYE and SUBSCRIBE itself, and gives one wish for each stream.
2. **What stays different: a door for sending.** `near_rule` names, one by one, the messages that can't start a sending. A type it doesn't know is refused, so a new one stays shut until somebody has asked what it can start. This is not a second list of rights. Part 3 replaces each refusal in it by "with a finger". With `--listen-only`, and over the line, `remote_rule` holds as before.
3. **Hold to talk comes first.** While the radio sends, only reads and stops of the page go on.
4. **The app's commands need no module of their own.** The frames do nearly all the work. Files go by the page's own download link and file input, as in a browser: Dashboard tried both in its web view. `builtin_firmware` is a file in the page's own folder there. Only writing the firmware becomes the connector's own work, below.

### Files
- **Out:** a link with `download` on a `blob:` address, as every page of ours has it; Dashboard's window asks where. **In:** `<input type="file">`. The formats are the app's own and the person picks the place, so each program opens the other's files.
- None of these files passes the connector, so none needs pieces. The firmware is the one that does.
- With `--listen-only` and from away: no restore, no firmware, no row that makes the radio send.

### The update: the connector writes, not the page
In the app the page drives the writing (`serial-update.js`). Inside Dashboard the page may go at any time, and an update that has begun must be finished. So:
1. **The page** picks the firmware (the one in its folder, from `pack.sh`, or a file), checks it as in the app (`fwimage.js`; a stock file must be one `stockimage.js` knows), and backs the radio up. That only reads: whatever dies then has changed nothing.
2. **It hands the image over:** `{"image": {"size", "sha256", "model", "release", "stock"}}`, then `{"piece": n, "data": base64}` of at most 40,000 characters, each answered by `{"piece": n}`. The connector keeps it in its own folder (`folder` in `hello`) and checks the SHA-256 of the whole. A piece missing or wrong: nothing starts.
3. **A touch starts it:** `{"write": sha256}` with a `press` that is down or was lifted less than a second ago, as for anything that can't be undone.
4. **The connector writes** on a thread of its own, so a `ping` is always answered: UPDATE_BEGIN, the chunks with their CRC-32, UPDATE_END, and after the restart the radio's own SHA-256 of what it holds. Progress goes to the page as words. The radio checks the image again before the erase and after it.
5. **A note in its folder** says what is being written. Each start of the connector looks for one and carries on by itself where the radio says it stands (UPDATE_STATE has the next offset and the image's SHA-256).

| What dies in the middle | What happens |
|---|---|
| The page, Dashboard's screen, Dashboard (`bye`, a crash, an update of its own) | The connector finishes, then ends |
| The connector | The radio waits for the rest for as long as it has power. The next start carries on |
| The cable | The same, by itself once it is back |
| The computer | The same. Without Dashboard: the companion app, or our page in a browser, on the same cable writes the whole firmware again |
| The radio's power after the erase | It starts only from the USB stick. "Leave the radio on and don't take its battery out" stands on the page the whole time |

- **USB numbers while it updates:** `5680:5740`, a serial port, the same as always. The port goes and comes back twice: into the radio's writer, then into the new firmware. Its name may change, so it is looked for by the numbers. `0483:df11` is the chip's own updater: only FW_UPDATE opens it, and that stays refused.
- **The port away on purpose:** `radio` with name null and "The radio restarts for its update.", and a try each second. The program doesn't end for it.
- **Back to the stock:** as in the app. Afterwards no HELLO goes out, since the stock firmware would read it as commands; the connector says that the stock firmware runs, and waits for a person.
- **Hosts:** none. The firmware comes with the page. GitHub's list comes last; every host in its redirects goes into `internet` then.

### Words for `tools/radio-connector/design.md`
In the table "From the connector":

> | `busy` | on, why, interrupt, part. Something runs that shouldn't be cut off. `why` is one sentence for the person, `part` how far it is (0 to 1), if you know. `interrupt` false: cutting it off does harm, as with a radio's firmware half written. While it is on, say it again at least every 5 seconds. |

Under "How it runs":

> - **While you are `busy`,** Dashboard asks the person, with your `why`, before Disconnect, before it closes, restarts or updates itself, and it holds off the computer's sleep. With `interrupt` false it sends no `bye` without that question, and after a `bye` it doesn't kill you after 4 seconds. The `ping` rule stays: no answer for 10 seconds and you are killed. `busy` is over when you say `on` false, when your program has ended, or 30 seconds after you last said it, so one that hangs holds up nobody.
> - **A flash that has begun is finished, even when the input ends.** Otherwise a connector ends within 4 seconds of `bye` or the end of its input. The one exception is writing the radio's own firmware: from the erase on, the connector finishes that first, sends nothing else, and then ends, 10 minutes later at the most. Meanwhile it holds the cable, and a second connector that Dashboard starts says so in its `why`. A dead battery or a pulled cable can still stop it, so there must be a way back that needs neither Dashboard nor this connector.

At a logout the system ends the program with SIGTERM: our 4 s limit there (`ends` in `main.rs`) has to wait for a flash too. How long the system then waits is not checked.

### Two programs, one port
The first keeps it, as now; the other says who has it. The app takes a port only at a press or after losing it itself. If it gets the radio in the middle of an update, it finds the radio's writer waiting and says so.

### Encryption keys
A key typed into the page would go through Dashboard's pipe as readable text. So `KEY_LIST`, `KEY_SET` and `KEY_CLEAR` stay refused. For the job of its own: the connector makes a key pair at each start, the page seals the frame to it with the browser's own cryptography, and only the connector can open it. That keeps it out of logs and files; it doesn't hide it from a Dashboard that is out to steal it. Until then keys are set in the companion app or on the radio.

## Part 3: sending, the design
- **The rule:** only a person's touch starts it, and it ends when any part between dies. `press` and `down` come from Dashboard's own screen, not from the page.
- **One door:** `near_rule` refuses each of these today. Then each needs a `press` higher than the last that started something, from Hold to talk or from the page.

| Kind | Starts | Ends by itself |
|---|---|---|
| Held: transmit key, TUNE while held, straight CW key | while `down` is true | at the lift; at a newer press; 1 s after the last repeat; when the page goes away |
| A tap: FT8 and JS8 sends, a text, a picture, TUNE, the SWR sweep, a beacon | `down`, or within 0.3 s after the lift | when it is through; at Stop; 3 s after the last word from Dashboard |

- **If the connector dies:** the held kinds end in the radio 1 s after the last PTT. The tapped ones run in the radio and end there with the session, 5 s after its last PING. That, and the sweep's end, must be measured before this opens.
- **A tapped send needs a leash of its own:** the hub's own PINGs would keep it alive, so the connector sends the matching stop when Dashboard has said nothing for 3 s.
- **Front panel keys** are held keys as a whole: which of them can start a send depends on the menu that is open.
- **The five rows** need a `press` to turn on, none to turn off.
- **The sweep** first needs its message in the firmware: start with band and steps, progress, points, end with a reason. One tap, then it runs by itself; the radio's own protections decide during it.
- **Before anything keys:** an independent review, a broken copy of every guard, a death of each part at each step on the simulated radio, then the owner at the radio.

## Next
Part 2.1: the page's client at the hub and `near_rule`.
