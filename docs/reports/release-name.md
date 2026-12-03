# release-name: the release name on the screen and in HELLO_ACK

Branches `release-name` in the fork (pushed first, last commit b258ffcd) and here (code 0a7a92e). Checklist gap A updated.

- Release build (`tools/release-version.sh 1.0-beta1`): the start-up screen says "version 1.0-beta1" and, at the foot, "based on UHSDR 2.12.2, GPLv3"; the menu's Firmware row says "1.0-beta1 U2.12.2"; HELLO_ACK ends in "1.0-beta1".
- Dev build (the header's "dev"): "dev-" and the fork's 8-character commit (`PMR171_FORK_COMMIT`, from the fork's Makefile, `git rev-parse --short=8 HEAD`), as "dev-ca1a39fa"; plain "dev" when the build had no git. One function, `Pmr171_FirmwareName()` in the new `drivers/pmr171/pmr171_version.h`, so `tools/release-version.sh` still writes `pmr171_release.h` whole. The screen no longer shows "fork <commit>" beside a release name. Non-PMR-171 builds unchanged (all inside `#ifdef PMR171_BOARD`).
- Protocol (1.3, additive): HELLO_ACK gains u8 n and n bytes (up to 32) after access. A link with no name set (`oproto_link.release` NULL) sends the 1.2 layout, so the shared vectors and older tests hold; the radio's links always set it. Older readers ignore it: the web decoder reads only the fixed part, and the C decoder reads radio-sent fields leniently. Chosen: sent to every client, not gated on the client's minor, since `OPROTO_MINOR` is still 2 while hop and crypt add their 1.3 parts; the minor's bump stays with the coordinator. `docs/protocol.md` table and section 7 updated.
- Web: `O.helloText(ack)` gives "protocol 1.2, firmware 1.0-beta1"; `web/app.js` shows it in the connect line.

Commits: fork ca1a39fa (screen, menu, header), fork b258ffcd (glue sets the links' name), 0a7a92e (oproto, test_oproto, web), and this docs commit.

Tests on 0a7a92e with fork b258ffcd: oproto: 0 failed; `node --test web/test/`:  tests 101 pass 101 fail 0 . New cases: test_oproto "HELLO_ACK release name" (encode, decode, 1.2 radio, cut short, too long, no name) and "HELLO_ACK release name from the link"; web `oproto.test.js` "HELLO_ACK: the release name (1.3)...". Fork syntax check (`-fsyntax-only` from `make -B -n`, full and RX-only image flags) of ui_menu.c, ui_driver.c and pmr171_oproto_glue.c: no errors, no new warnings. `make -s -C firmware check test` ran past its 280 s cap (the parts printed passed); not a result.

Not run (need the build lock): `tools/build-uhsdr.sh` for the full and RX-only images, `merge-check.sh`, panelsim. Left: the images built, and a look at the screen and the Firmware row on the radio (the row's width, "1.0-beta1-test.2 U2.12.2" is 24 characters, is unchecked).
