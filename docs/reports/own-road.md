# A direct line between a paired device and the app at home, from anywhere (own-road)

29 Dec 2026. A design: nothing of it is built. Branch `own-road`, from `remote-sound` 02041fedc. No radio and no router was touched, and no lookup network, relay or server was contacted; web pages and published source were read. "Read" below means read there, "run" means run in the sealed lab, "reasoned" means neither.
## The answer
Peer to peer holds up, with one thing only a try can settle: whether a given mobile network keeps the same outside port for every connection. The two apps pair once on the home network. Away from home the device calls through BitTorrent's public lookup network (the mainline DHT), which nobody owns, and both ends then send to each other at the same moment, which opens a direct encrypted line. No opened port, no server of ours or of a company, no relay, no monthly cost. Where the networks don't allow it there is no line, and the app says so.

Decided by the owner on 29 Dec: peer to peer, no silent fallback; pairing on the home network only, as a rule in the code; security first. The road stays off in every build (`FAR` false, with a test, as `REMOTE_MAY_SEND` has) until the review below is through.
## Pairing, at home only
- An unknown key gets past TLS only when a code is open **and** the device is on the same local network. Today `admits` (`app/src/remote.rs:516`) asks only for the code, and `lan()` (`:121`) also lets in 100.64.0.0/10. Pairing must refuse that range; a paired device may go on using it.
- The same network means: the caller's address lies in the subnet of the network card it came in on, that card is a real one, and the caller isn't this computer's gateway (some routers put their own address on what they pass in). A real card is Ethernet or Wi-Fi: on Linux not point-to-point and without `tun_flags`; on Windows of type 6 or 71 and marked as hardware. That leaves VPNs out by what they are, not by their addresses. The device checks the same before it sends a code, and says: "Pair at home first. This device and the computer at home must be on the same Wi-Fi or cable network." No setting changes it.
- They hand each other: both certificates' SHA-256 (as today), the home's local addresses, a 32-byte secret for this device alone, and some lookup nodes the home knows. "May connect from away" is a tick per device at home, off until set.
## The call
1. **Same Wi-Fi first, always:** the known local addresses over TCP as today, 1.5 s ahead of the rest. A wrong computer at the same private address elsewhere fails its pin and is skipped; today that ends the attempt for good (`road.rs`, `after_knock`).
2. **The last known outside address**, at the same time. If the line broke under 10 minutes ago the home end still sends to the device's last address, and it gets in with no lookup (run: at once, 3 of 3).
3. **The lookup, only when both fail.** The device asks three nodes what its outside address is (they answer with address and port, BEP 42), reads the home's record and leaves its own: "call me at this address". Both records are signed (BEP 44), sealed with ChaCha20-Poly1305 and always the same length, at places in the network that follow from the secret.
4. **The home end hears it** by asking three of the nodes that hold the call record every 10 s. That one small question also keeps the router's way open and shows the home's own outside address. It then sends to the caller four times a second while the caller sends to it. In the lab it also worked when the home sent first.
5. **IPv6** where both have it: the address is in the sealed record and both send at once. No port changes there; only firewalls stand in the way (reasoned). The lookup itself stays on IPv4, all the library knows.

Time: about 10 s as a rule, 20 s at worst, up to 10 s of it the wait for the home's next question (reasoned from round trips; the real network was not measured). The app gives up at 40 s. Traffic, from the message formats: at home about 390 MB a month for each device allowed away, plus the library's own upkeep, not worked out; on the device about 39 kB and 120 packets a call, then nothing but the line (about 28 MB an hour with sound at 24 kbit/s, reasoned). An address that changes shows in the home's next answers, so within 10 to 20 s, and a new record goes out at once. A line in use breaks, and the device calls again.
## Where it can't work, and the words
A router either keeps one outside port for a program or gives it a new one for each place it sends to. Read: in 2016 the mildest kind found was the changing one in 40 % of mobile networks with shared addresses, and under 2 % of home routers did it ([study](https://arxiv.org/abs/1605.05606)). In 2025 hole punching worked in 70 % ± 7.1 of tries over 85,000 networks ([study](https://arxiv.org/abs/2510.27500)).

| Run in the lab: two Linux routers, no way out | Direct line |
|---|---|
| Both keep their port (6 runs), and the device waiting for the home to send first (3) | yes, 1.8 to 5.0 s |
| The device's port changes, home router strict; the home's changes; both change | no |
| The device's port changes, home router lets in any port of an address it has sent to | yes, 3 of 3 |
| Lookup blocked for the device, nothing recent | no |

| Known after | What you read | Tries again |
|---|---|---|
| 0 s | Calling your computer at home… | |
| 8 s, no node answers | This network lets no call out to your home. It may have no internet, or it may block the lookup OpenPMR uses. Try another network, such as your phone's hotspot. | each minute, and on a new network |
| 5 s, record over 70 minutes old or none | Your computer at home has not been heard from since 14:05. Is it on, with OpenPMR open and sharing switched on? | each minute |
| 5 s, both ports change | This network and your home's internet line can't be joined directly. Both give every connection a new port, so neither finds the other. Another network may work. | on a new network |
| 40 s, called and no way in | Your computer at home is there, but no direct line could be made from this network. Your pairing is fine. Another network may work. | after 1, then 5 minutes, and on a new network |

One changing port has a trick: 256 ports at once on the device while the home tries 100 a second. It worked in the lab (3 of 3, under 6 s), but it looks like a port scan, and some networks give a customer only 512 ports (2016 study). It is left out.
## What a mobile network sees
- **The line** is QUIC with TLS 1.3, which browsers use. It names no program in its opening message, neither ours nor another. Nothing is home-made and nothing poses as something else. No disguise cures a shared address.
- **The lookup** is readable as BitTorrent's. The device therefore uses it last, once a call, from a random port (the library takes 6881 unless told otherwise, the port BitTorrent is known by), starting from nodes the home gave it. The regular asking is done by the home end.
- **Blocking:** in 2009 about 10 % of the people who ran a public test had BitTorrent slowed, most often by both port and content ([study](https://www.usenix.org/legacy/event/nsdi10/tech/full_papers/dischinger.pdf); its testers were self-chosen). 3 to 5 % of networks block all UDP (RFC 9308). I found no measurement of today's mobile networks and this lookup: not known.
- **Lookup blocked, direct line possible:** no line, unless one ended under 10 minutes ago from the same address. The home end answers only addresses named in a sealed call, and that rule isn't loosened. Once a line stands, a blocked lookup no longer matters.
## What the security review must prove
| Attack | Answer | Proof |
|---|---|---|
| A stranger on the internet | A packet from an address no sealed call named is dropped before QUIC reads it: no answer at all. Someone sharing the device's mobile address gets as far as TLS, which wants a paired key. | 10,000 packets of all kinds from outside: none answered |
| A stranger on the same Wi-Fi while a code is open | 3 tries at 100,000,000 codes in 5 minutes, SPAKE2 tied to the TLS session. They can use the tries up; then no one is paired, and the app shows it. A new device only listens. | wrong codes; a code carried over from another session; a VPN, a bridge, 100.64.0.0/10 and the gateway refused |
| A stolen tablet | It can do what it was allowed, never send, until Remove or "Cut them off" is pressed at the home computer. There is no way to do that from afar. | both end the line and the road at once |
| A removed device | Home forgets its secret and key and takes a new port. Every device has its own secret, so nothing changes for those that stay. It still knows the last address, which answers it nothing. | the removed one gets silence, a second device goes on |
| Whoever runs lookup nodes | Can't read or forge a record. Can hold it back (no line), lie about an address (two of three must agree) and see which two addresses use one record. | nodes that lie, stay silent or send rubbish |
| An old message again | A call counts once and its number must rise, also after a restart; no early data and no tickets in TLS. | each record and packet sent again |
| A flood | One table look-up a packet, 16 callers at most, no answer larger than the question. A flood that fills the home line can't be stopped by any program. | a flood while a paired device gets in |
| A false home | The pinned certificate, in QUIC and again in our own TLS inside it. | the right address with the wrong key |

**Sharing off** closes the socket and stops all asking. The home's last record tells each device "off", "cut" or "removed", sealed, and is gone from the network within about two hours.
## Whose code
- **Libraries:** quinn 0.11 (QUIC), rustls and ring (TLS, sealing), spake2 (the code; never audited, its README says), mainline 8.0 (lookup, signatures, every record that is read). Whether quinn or mainline had an outside audit was not looked up; `cargo audit` belongs to the review.
- **Ours,** about 650 lines (an estimate): the same-network rule, the drop rule in front of QUIC, the 10 s question (it only looks for three fixed marks in the answer and hands the record to the library), the call and its words, and a loopback pipe, so that the reviewed link in `remote.rs` runs inside unchanged. On this road that link refuses "pair", and wants the same key inside as outside.
- **Cost:** `Cargo.lock` grows from 497 names to 522 (counted). Licences MIT, Apache-2.0, BSD-3-Clause, ISC or Zlib, all fine in a GPLv3 program. They ask for Rust 1.88 at most; `Cargo.toml` says 1.77 and must rise; the Windows build uses 1.100.1. Both have Windows code (quinn) or use only Rust's own sockets (mainline); neither was built there. The size in the program is not known until it is built.
- **Alive:** mainline's last release was on 30 Sep 2026, quinn's on 14 Sep. mainline's makers count over 10 million nodes (their figure).
- **Traps in mainline:** it starts to serve strangers by itself after 15 minutes if it finds itself reachable, so every request must be refused; its list of first contacts holds a company's name and must be replaced; its plain calls are marked as going away, so use the async ones.
## Nobody else's server in the build
The lookup needs one known node the very first time. After that the home keeps its own list of 200 and gives it to each device. For that first time I propose two names run under open-source projects, `dht.libtorrent.org` and `dht.transmissionbt.com`, used only while the list is empty. They see one address, once. Who pays for those computers is not known. **This needs a yes.** The test: the app runs in a sealed network that records every packet; any other name or address fails it, and a deliberate stray packet first shows that the recorder works.
## A home that has changed
- New provider, line or router: nothing to do, the record follows.
- New computer: pair again at home, or move the app's folder, which holds the key and the list. Both computers sharing with one key would take calls from each other, so the old one goes off.
- A restored backup: record numbers go on from the clock or the last one seen, whichever is higher.
## The other roads
- **A, a port opened by hand:** out by decision; it fails behind carrier NAT, and a new address has nobody to tell the device.
- **B, iroh:** its own documentation makes first contact through a relay, so without one it can't open a way between two routers. 641 crate names, and a company's relays as its usual setting.
- **C, our own meeting program:** needs a public machine, so a port or a rented server. Out by decision.
- **Other public networks:** Tor carries everything through volunteers' computers, so it isn't direct. IPFS's lookup would do the same job through a library with 42 direct dependencies to mainline's 14.
- **E, what is beside the device:** a phone on another network helps as a hotspot, by hand, for its data. A phone app would be one more program. A second radio could carry the few bytes of a call but not the sound, and each one is a transmission. Nothing to build.
- **What it takes:** pair once at home, set the tick, leave the home computer on with the app open. Monthly cost: none beyond the traffic. Others see: both providers and about 20 lookup nodes see the two addresses and the times; nobody sees the contents.
## The try, before building (needs a yes)
One small script, no radio, no OpenPMR, nothing installed or opened. On the mobile network, then at home, it asks 8 lookup nodes from one random port, waits a minute and asks again: under 10 kB. It prints only: how many answered, whether address and port were the same from all, whether they lasted the minute, IPv6 yes or no. The ports settle most of it. If the mobile one changes, a second step of 20 s has the two ends send to each other, addresses typed by hand, to see whether the home router lets it in. The two first contacts and about 8 strangers see each address once.
## Next
Out of date once built: `docs/roadmap.md` item 55 (WireGuard, a relay); `remote-link.md` "Least sure of" 4; the connector's `address` field, which is needed at pairing only. The order: the yes to the first contacts and the try; then the same-network rule, which today's link should have anyway; then the road, off; then the review.
