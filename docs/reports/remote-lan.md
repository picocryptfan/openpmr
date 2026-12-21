# Remote over the LAN, part 1: the app's server (remote-lan)

21 Dec 2026, job 9 part 1 of the USB control plan (#237, §3 and §4 job 9). Branch `remote-lan` from `origin/app-hub` 69777f7b (#250). No radio, no firmware build.

## Status
In progress: code written, first cargo run pending.

## Next
Run `cd app && ../tools/capped.sh 8G timeout 2400 nice cargo test --no-fail-fast` once no merge check runs, fix what fails, then the draft pull request.
