# Our page inside Dashboard does what the companion app does (29 Dec 2026)
The rule: on a connection of a kind the page may do what the app's own window may on that kind. On the cable that is everything. From away it is `hub::remote_rule`, unchanged, for both. Until part 3 is built and reviewed, nothing the page sends can start a transmission, on either.

## Part 1: what there is
"Reads" and "writes" are messages to the radio. Today every page inside Dashboard has only the paired devices' list, on the cable too. **R** the rule in `page.rs`, **F** files, **N** the internet, **S** starts a sending. Who builds it is us, unless it says Dashboard.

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
| Update: back up, write, carry on, back to the stock | hidden | R, F, "busy" at Dashboard | 2.3 |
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
4. **The app's commands behind one module.** Most of them need nothing: the page's frames do the work. What is left is files, and `builtin_firmware`, which is a file in the page's own folder there. So one small module, `app/link/src/files.rs`, used by both programs.

### Files
- **Where:** `OpenPMR` in the person's documents folder. The connector writes and reads there and nowhere else, so nothing asks for a file window. Today the app saves through its web view, and its file window can open that folder, so each finds the other's files.
- **Out:** the page sends `{"save": {"name", "part", "of", "data"}}`. The connector takes the name's last part only, lets on letters, digits, dot, dash, underscore and space with one of the known endings, writes to a temporary file, flushes, and renames. It never writes over a file: the second gets " 2". It answers with the full path, and the page says it.
- **In:** `{"files": [".csv"]}` gives names, sizes and dates, newest first; `{"read": name}` gives it in parts. No link is followed out of the folder. 8 MB at most.
- A later file window of Dashboard's ("Files go in and out through Dashboard's own file window") comes on top, for another place. It isn't needed for any of this.

### The update
- **The file.** The firmware in the page's folder, put there by `pack.sh`, with its manifest. The page checks size, SHA-256, model, addresses and the vector table (`fwimage.js`), and the radio checks all of it again. Nothing is fetched. A stock file comes from the files folder and must be one `stockimage.js` knows. GitHub's list needs the internet, so it comes last.
- **Who does what.** `serial-update.js` drives it as in the app: backup, write, check. The connector carries frames and knows from their types that an update runs.

| What dies in the middle | What happens |
|---|---|
| The page, or Dashboard's screen | The radio's writer waits and keeps what it has. The page comes back, finds its mark in its store and offers "Continue the update" |
| Dashboard or the connector | The same. The port is let go, so the companion app can also finish it: it writes the whole firmware again |
| The cable | The same. The connector looks for the port again after 3 s |
| The radio's power | Before the erase nothing has changed. After it, the USB stick starts the radio, or its rescue takes the update again. "Leave the radio on" stands on the page the whole time |

- **The port goes and comes back** twice: into the writer, then into the new firmware. The connector says "The radio restarts for the update" instead of "The cable went away", and tries every second, for 60 s, while its update runs.
- **Dashboard must not stop it.** A new message, `{"type": "busy", "on": true, "why": "The radio's firmware is being written."}`, off again at the end. While it is on, Dashboard asks before it closes, sends no `bye` for a suspend and doesn't restart the connector for a changed setting. The `ping` rule stays: a connector that hangs is still killed, and the table above holds.
- Back to the stock: as in the app. Afterwards the connector sends no HELLO, since the stock firmware would read it as commands. It says "The radio runs the stock firmware" and waits for a person.

### Two programs, one port
The first keeps it, as now; the other says who has it. The app takes a port only at a press or after losing it itself. If it gets the radio in the middle of an update, it finds the writer waiting and says so.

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
