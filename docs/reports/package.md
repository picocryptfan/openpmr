
## package-1

- FW-NEW.bin: SHA-256 d8a8b45523517fa3c71212c2284e183744376ae4d77cc3026b8bd95cce02c62f, 1,135,232 bytes (limit 1,179,648). Two builds from nothing gave the same hash (`build-twice.txt`, toolchain check ok, 19 entries). Layout and EEPROM checks ok on its ELF.
- Commits built and archived: main 190ce136f81bc17c8f5debc7d9ba86227cbff342 (branch package, the brief's commit), fork b7e1a21488c4033c452fd5c80783aebd714f09c0 (pmr171). The archives name those hashes, no tags (source-archive.sh takes any ref). The scripts and guide came after, in 713e67c0 and the commit before it; they are not in the image.
- Zip: ~/Work/rc/1.0-beta1-test.1/OpenPMR-1.0-beta1-test.1.zip, 38,324,140 bytes, 57 entries: README.md, firmware/ (FW-NEW.bin, SHA256SUMS), app/ (tracked files of web/ without web/test/), start-linux.sh, start-windows.bat, start-windows.ps1, source/ (two archives, SHA256SUMS). No stock firmware, vendor/, swd/, dump or key (listing checked).
- Checks: sha256sum -c ok in out/, in the unzipped firmware/ and source/; bash -n ok on both shell scripts; Linux start script through capped.sh, from the repository and from the unzipped package: index.html 200 text/html, a .js 200 text/javascript, a missing file 404, bound to 127.0.0.1 only, stops on TERM with the server gone. The first run showed a backgrounded run ignores INT, so the script now traps INT, TERM and HUP.
- Source archives: only tools/swd/ (ours) and the fork's freedv dump.c match vendor, swd, dump or key patterns.
- Untested: start-windows.bat and .ps1 (not run anywhere; the guide says so), the browser window opening (tested with OPENPMR_NO_BROWSER=1), the stick and cable installs on a radio, TX. The guide's TX line says untried; update it after the owner's test, then rerun tools/tester-zip.sh into a fresh R (it refuses an existing zip).
- Guide's unverified points: update key BAND (from docs/install.md), the udev rule line (standard form, not tried here).
- Next: the coordinator reads the guide, updates the TX line and known issues after the owner's sitting, and re-zips.
