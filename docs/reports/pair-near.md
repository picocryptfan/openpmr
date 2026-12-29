# Pairing only on the same home network, a fixed rule (pair-near)
29 Dec 2026, branch `remote-link` (draft #487), from ed13299e7. No radio. The owner: "the pairing needs to happen first with the devices together in the same network", and "we can make device pairing mandatory on a home network. If that is the secure route".
## The rule (`app/link/src/near.rs`)
A key that isn't on the list gets past TLS only when a code is open **and** the device is near. Near means all of these:
- The other end's address is private or link-local IPv4 and lies in the subnet of the card its connection came in on. 100.64.0.0/10, public addresses and IPv6 (the app doesn't listen on it) are never near.
- That card is real. Linux: type 1, with a `device` in /sys (which a bridge, a container's card and a tap don't have), not point-to-point, no `tun_flags`, not a mobile modem. Windows: type 6 or 71, and marked as hardware.
- The other end is neither this computer's gateway nor this computer.
- The other end is a neighbour on a real card: the system's own list has a hardware address for it there (Linux `/proc/net/arp`, Windows `GetIpNetTable2`). A device behind another box or a router has none, whatever its address is.
- What the system doesn't say counts as not near. That holds for the list of neighbours too, unreadable or empty: two ends of a TCP connection on one network have found each other's hardware address before the connection stands, so a device at home is always on it. On macOS nothing pairs: no build for it exists here.

Linux takes the card from the kernel's own record of the connection (`IP_PKTOPTIONS`), not from the address that was asked for: a VPN's far end that uses an address of the home network still came in on the VPN's card. Windows takes the card with the address that was asked for, and the way back must lie over the same card (`GetBestInterface`).
- **At home** (`remote.rs`): each connection gets its answer once, before TLS, and one of two TLS settings by it. A stranger from elsewhere hears the refusal every stranger hears, and uses up no try. A paired device that sends "pair" from elsewhere is closed unanswered, also without a try; its ordinary connection goes on from anywhere `lan()` takes, 100.64.0.0/10 included, as before.
- **At the device** (`road.rs`): it looks before it sends anything, so that the person hears why. This look is for the words; the home's is the one that counts.
- No setting, argument, environment word or build option reaches the rule. `nothing_turns_the_rule_off` and `no_setting_reaches_the_rule` fail when one is added.
## One computer, both ends
A finished connector and the finished app on one computer: **refused**, by the app, over 127.0.0.1 and over the computer's own network address. It is safe because the app never counts itself as near: a program that passes on a line from the internet would look just like that. The connector's own look lets 127.0.0.1 pass, since `run.py` and Dashboard's tests need it; the app at the other end still decides. The tests' home end takes 127.0.0.1 because it is a test program (`cfg(test)`), which no app or connector holds.
## What a person sees
- Device: "Both devices have to be on the same home network to pair. Put this device on the Wi-Fi or cable network of the computer at home, with no VPN in between, and type the address and the code its app shows there. If both are on it already, one of them may reach it through a virtual switch or a network bridge, as computers with virtual machines do: pairing needs a plain Wi-Fi or cable connection."
- Home, under the code, which stays good: "A device that is not on this home network asked to pair, and was refused. ..." with the same advice. After the code ran out it says so too.
- When only the home end finds the two apart, the device can't be told so without telling every stranger that a code is open: it says "The code was not taken", which names the home network now.
- The manual, the two pages' hints and the changelog say it too.
## Two changes the rule made necessary
- **The address shown at home** is the home network's, also with a VPN up. Before, it was the VPN's then, over which nothing can pair now.
- **A new address without a new pairing**: a device paired over the home network had no way in the app to use its private-network address afterwards. The same name, the new address and an empty code change it; the computer's certificate stays pinned. In the connector the `address` setting does that already.
## Choices to look at
- **A phone's hotspot** with both devices on it counts as the same network, by the rule itself. Wanted, in our view: the person holds both devices, and the code is still needed. The device that makes the hotspot can't be one of the two: it is the other's gateway.
- **"Home" is any network of a real card**, a café's Wi-Fi too. There the 8 digits, 3 tries and 5 minutes are the guard, as before.
- **A virtual switch or a bridge** (Hyper-V's external switch, a Linux `br0`) is refused though the devices are together. Windows' word on the card behind the switch could not be looked at: there is no Windows computer here. So the limit is in the words at both ends. The code is one place, `real`.
## Seats, cards and words (`pair-near-2`, 29 Dec 2026)
- **Seats.** Of the 24 connections at once, 4 are kept for addresses a paired device has come from. Of the other 20, strangers that aren't near share 8 (`MAX_FAR`), at most 3 for one address (`MAX_FAR_EACH`), so a new device at home always finds a seat beside them. An address that a paired device has come from isn't counted there. One that holds its 3 is closed without a new look at the cards. A paired device at an address away from home that is new to the app is a stranger until TLS has seen its key, so it can still be turned away while others hold the 8; with 3 for one address that takes three addresses, as before.
- **The page** says for 30 s after a connection was turned away whose connections hold the seats: those from outside, or all.
- **No real card**: no address and no code are shown, but why, and what to do. "Add a device" can't be pressed then.
- **The look at the cards** for the page's address is done before a lock is taken: "Cut them off" doesn't wait for it.
- The device's words for a home that doesn't know it say "at home", and the home's note says that nothing got in.
- `run.py --net` says that it needs `openssl`, and ends at once without it.
- **Checked** on 3b41fde57: link 210 passed, 0 failed, 4 ignored; connector's own 2 passed; web 975 passed, 0 failed; `run.py --net --only apart` 5 right, 0 failed. The finished code on made-up networks: 18 rows of 18 as expected, a new device at home paired 6 times of 6 while three addresses from away held all they could. 17 guards undone one at a time: each made a test fail. Not run on Windows: `windows-app` on GitHub builds it, and nobody has paired there yet; what its list of neighbours holds right after a connection was not seen. Not tried between two computers with real cards.
## After the second look (`pair-near-3`, 29 Dec 2026)
- **The way there** (85c1c1948). This computer's own way to the other end must go over no gateway: Linux by `/proc/net/route`, Windows by `GetBestRoute2`, whose next hop is then all zeros. A policy route in another table isn't seen on Linux.
- **Rows that move by themselves** (bc8c936d8). "Satellite", "Tune power" and "Power in watts" show other words with the same value when a pass, the band or the mode changes: no hand. A new value still is one. The hub asks for the three values once a session, so the first change counts right too. A test holds the list to the rows that `web/settings-table.js` marks (`live`, `glue`, `tenths`): a new one fails it until it is sorted. Read for it: where the firmware takes each row's value and words from (`row_get`, `st_row_text`, `st_text`). No other row's words move while its value stays, but for "Line in gain", when somebody picks another microphone.
- **Values that follow a device's own change** stay as they were, let pass once in 5 s: "Power in watts" between HF and V/UHF, each with a figure of its own. No list can tell that from a hand on the same row.
- **"The person has read it"** runs off the window's own thread (1105c508b), and a test holds every command in `commands.rs` to that.
- **Words** (b257d982f): when all places are held the page no longer says that the cause is at home, and the manual no longer promises a place under very many connections.
- **Checked** on b257d982f: link 215 passed, 0 failed, 4 ignored; connector's own 2, the app's own 22, web 975 passed, 0 failed; `windows-app` on GitHub builds it, and no test ran on Windows. Not run again on it: the made-up networks with the finished code, and the guards undone.
## Limits
- A VPN that ends in the router and puts the far device on the home network itself, with an address of it, looks like a device at home. So does one behind another box that puts its own address on what it passes in, when that box isn't the gateway.
- What Windows says of a card is Microsoft's documented mark, not tried on a Windows computer; whether every VPN driver there leaves the mark off is not known.
- Two computers with real cards, the case that must work, were not tried: this job had one computer. It works on made-up networks, and between two network namespaces once "hardware" is left out of the rule in a scratch copy: the kernel's card, subnet and gateways are then read right at both ends.
## Commits and checks
1d5d8cc47 the rule, both ends, the words and the tests; 17aed3685 the manual and the changelog; 1f0e760d1 and 80645ff61 what Dashboard asked for (`takes-log`, an end that was meant). No new crate: `libc` and `windows-sys`, in the lock file already, are named by the link now. All on 17aed3685:
- `cargo test --offline --locked` in `app/`: app 21, link 203, connector 2 (`needs.rs`) passed, 0 failed, 4 ignored (helpers other tests start). Web tests: 968 passed, 0 failed.
- `run.py --check` with the finished connector: 137 right, 0 failed. In networks of its own (`--net`): the new row "pairing from another network" 5 right, 0 failed; the sound at 20 ms and 1 % lost, paired near and then connected from another network, 4 right, 0 failed. The other `--net` lines were not run again.
- Broken copies: 17 of 17 of the rule alone and 9 of 10 of the link are caught by a failing test, and the copies with nothing undone pass. The tenth, a new field in the server's settings, stops the tests' build, which is meant. The copy without "hardware" makes the row "pairing from another network" fail.
- Windows: GitHub's `windows-app` build passes, so `near.rs` compiles there. No test ran on Windows.
- Not run: the merge check, a radio, a Linux package with this rule in it.
## Next
1. The security review: `near.rs` whole, then `admits`, `waits_for`, `Doors` and the top of `pair` in `remote.rs`.
2. A pairing between two computers on the home network, and one from a phone's mobile network over a VPN, which must be refused; one of them with Windows.
