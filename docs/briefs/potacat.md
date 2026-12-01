# potacat: what POTACAT does, against our plan for phones and laptops

Agent: pmr171-dev, Opus xhigh (a design review). Call budget 35, hard: about 20 for reading their side and ours, 8 for the report, the rest spare. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 15:29 UTC by the coordinator. Docs lane, this repository only: worktree `~/Work/pmr171-wt/potacat`, branch `potacat` from `master`.

## Why

The owner, 1 Dec 2026 15:28 UTC: "Can you send an agent to look at potacat? And compare what it does to our plan for phones and laptops? Where our plan is better and where their plan is better?" Our measure of done is the owner's: every ham radio need met by the radio plus a phone or laptop, with no other software, and the radio controlled 100% from a phone or a laptop's app (`CLAUDE.md`).

POTACAT, from a quick search by the coordinator (check it, don't take it as given): an open-source desktop app (Windows, Linux, Mac) that gathers POTA, SOTA, WWFF, DX cluster, RBN and PSKReporter spots and tunes the radio to one with a click over CAT (Hamlib, FlexRadio, serial). It has FT8 and FT4, JS8, SSTV, PSK31 and FreeDV built in, an ADIF log that it forwards to other loggers, and remote use from a phone through a browser client it serves itself or a paid phone app (ECHOCAT), plus an optional paid cloud relay. Sources: `https://github.com/Waffleslop/POTACAT` (README, `docs/user-guide.md`, releases), `https://docs.potacat.com/`, `https://potacat.com/remote/`.

## Read

- Ours first, by section: `docs/link-plan.md` (all of it, it's short), `docs/protocol.md` (headings, then the parts on audio, CAT and control), `docs/coverage.md` (the rows that name a phone, laptop or web app part), `docs/roadmap.md` (search app, web, phone, laptop).
- Theirs: the sources above, fetched with `curl -sL` (GitHub's API and raw files for the repository's tree, licence, README and user guide; the two web pages). Send no user or project details in any request, and use a plain user agent. Read source only to settle a question the docs leave open (how audio reaches the phone, how a phone or laptop signs in, what the browser client can do). Download nothing to run: no installers, no builds.

## What to do

1. **What POTACAT is:** its parts (the desktop hub, the browser client, ECHOCAT, the cloud relay, the laptop pairing), what each does, how the radio, audio, PTT and the phone connect, which radios it supports and how, its licence, its prices. Twenty lines at most.
2. **Side by side:** a table, one row per area, with ours and theirs in a few words each. Areas: what must be running besides the radio, setup, phone, laptop, audio path and latency, remote over the internet, sign-in and security, spots (POTA, SOTA, cluster, RBN, PSKReporter), logging and uploads, digital modes (FT8, FT4, JS8, SSTV, PSK31, FreeDV, RTTY, CW), memory and settings control, offline use, cost to the user, radios supported.
3. **Where our plan is better, and where theirs is,** each point with its reason, judged against the owner's measure above. Be fair to both: a point where they're ahead counts as much as one where we are.
4. **What to take from them:** features or ideas worth adding to our plan, each with where it would go (radio, web app, laptop app), a rough size, and the doc and section it would change. Say whether POTACAT could drive our radio as it stands, through the CAT our firmware answers (`docs/protocol.md`), and what it would take if not. Say whether their licence lets us reuse code in our GPLv3 fork or web app, or only ideas.
5. **Report** `docs/reports/potacat.md`, at most 80 lines, in our own words: no copied passages, no screenshots or images of theirs. Commit it to `potacat` and push.

## Leave alone

No code, no device calls, no changes to our plan docs: suggestions go in the report, and the owner decides. No accounts, sign-ups or forms on their sites. No legal commentary beyond what the licence allows us to reuse.

## Done when

Branch `potacat` is pushed with the report. Hand back at most 10 lines: the three strongest points each way, and the top things to take.
