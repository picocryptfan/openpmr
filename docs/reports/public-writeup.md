# public-writeup-1 report

Files: `README.md` (79 lines, with Known bugs and Report a problem), `docs/public/facebook-post.md` (under 180 words, with the SimpleX invite and the hold line), `docs/test-pass-2026-12-06.md` (68 lines, 24 rows plus the 9 known repairs). Each committed alone and pushed on `public-writeup`.

Checks: 6 local links in the three files, 0 missing (script). Limits met (120 lines, 180 words, 100 lines). Grep for legal, law and licen: only the README's Licence section. No owner quotes or personal details.

Where the sources disagree or I chose:
- The brief says TX unlocked by default. The changelog and tester guide say the test builds ship with TX lock on. The README says both: off by default in the firmware, on in the test builds.
- Coverage says 0 rows done on the radio (counts of 3 Dec: 33 built untested). The roadmap says 19 built and host-tested. I used no counts and pointed to the coverage table.
- `docs/tester-guide.md` is headed test.5 and describes a browser app; the latest is test.6 and the brief calls it a desktop app. Not edited (outside the job).
- The tester guide and `docs/test-record.md` still mention a dummy load; the project has none. Not edited.
- "What works on the radio" lists only what STATUS.md and the coverage notes record as seen. USB stick install and going back to stock are listed as untried without the probe (roadmap, "Never yet tried").
- I merged `origin/master` (1 commit, no conflicts) first, so `LICENSE` exists for the link.
- The first commits had attribution trailers by mistake; they were never committed (the commit was refused and redone plain).

SimpleX link is the placeholder SIMPLEX-GROUP-LINK in the README and the post, for the owner to fill in.

Next: the coordinator reads the three files, and the owner runs the test pass; the results become the repair list for Monday 8 Dec.
