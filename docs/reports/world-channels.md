# World channel lists (25 Dec 2026)

Branch `world-channels`, from `docs-12a` (e9a40994d), with `batch-12a` at 142f11b7c merged in (a91a179e7). The table by region and the app's page are done. Nothing was tried on a radio, and no image was built.

## The table by region (de409bedb)
- 62 lists in seven areas (North America, Everywhere, Europe, Asia, Australia and New Zealand, South and Central America, Africa), merged from the 77 by country as the owner's review page has them. 1,492 different channels; 1,601 rows, since some lists of one area share channels with another's.
- What countries share is one row. The rest say whose they are in the new `place` column ("Canada only", "US only", "repeater"). A US marine number that differs is in the note ("1005 in the US").
- `tools/worldchan/lists.tsv`: `areas` beside `regions` (the radio's Region values), `flag` (`digital` or `ended`: not ticked at first) and `grids` (a merged list can have several).
- To drop a list, put `#` in front of its line. To drop it from one area, take that area out of its line.
- `before.tsv` holds the 77 lists' channels, for the test that each is still there once. A channel dropped or corrected on purpose changes there too.
- North America has 184 different channels in 10 lists; Everywhere has 144 in 12.

## Different from the review page's script
- SO-50's 74.4 Hz row is kept. The script joined rows by frequency only and lost it: the same pair as SO-50 with another tone.
- Canada's 87B and 88B are data channels now (AIS): source 18, the page of Canada's channels, says so. The table before had them as voice.
- Lists whose numbers were our own (ham, time, VOLMET, HF marine) are numbered again from 1 in each merged list.

## For the radio (table only)
- `wc_order` holds each area's lists by type, `wc_area_first` where each area starts, `wc_region_area` the area each Region value opens on (not set: Everywhere). A list has `areas` and `flag`; a run's text has the place as a third string.
- The table counts 16,891 bytes by its own sizes (16,425 before).

## The app (aff1ff1ff and after)
- `web/world.js` (the logic) and `web/world-ui.js` (the page): the button Channels by region on the Channels page. It asks where the radio will be used, and the Region setting (16817) makes the first guess. By type shows every list with its areas.
- Ticks for an area, a type, a list and a channel. Search by name or MHz; while it holds something, a tick covers the channels it shows.
- At first an area's lists and Everywhere's are ticked, but not a list with a flag or with a channel no second source confirms. North America starts with 290 of the 330 different channels it shows ticked.
- Adding goes through the page's confirm step into empty places only, from the lowest. A channel already on the radio, or ticked in two lists, goes in once. What doesn't fit is listed as left out. Data channels get the skip flag.
- Just before writing, the page reads those places on the radio again. If one was filled meanwhile, nothing is written.
- The page's write also sends edits already waiting in the table, as the repeater import does. The confirm step says so.

## Tests (on a91a179e7; only this report changed after it)
- `pytest tools/worldchan`: 48 pass. `make run-worldchan`: 15,013 checks, 0 failed. `make check` passes.
- `node --test web/test/world.test.js`: 17 pass. All web tests: 871 of 871 pass; the one that failed before, the settings pages against the radio's table, came mended with `batch-12a`.
- Each rule broken once in a copy: 43 for the table, 36 for the app, all caught.
- Pictures at 390 and 1280 px, from the demo: nothing goes past the edge.

## Checked against the source pages (the table before the merge)
- Every source page was fetched again and searched for every row's frequencies. Two refused (HTTP 403): the US Coast Guard's channel list and WSPRnet. The 51 US marine rows match Wikipedia's table, and 50 of them 47 CFR 80.871.
- Given by their ends and step only, so checked that way: PMR446, Thailand, China, and most rows of the Polish and Russian lists.
- Looked for and not found: a second page for UK M and M2, LPD433, Taiwan, India, South Africa 29 MHz, Sweden 69 MHz, Norway hunting, EBC, VOLMET, 60 m in Ireland and Bahrain. 293 rows are marked as not confirmed.

## Next
1. The owner's choices of lists to leave out: one line each in `lists.tsv`, then `python3 -I tools/worldchan/gen.py`.
2. The app's page against the radio itself: read, add one short list, read again.
3. The radio's own screens (`world-read` and after, in the design).
