# cw-text: typed CW, presets, QRSS, Koch and RTTY's encoder (report)

Brief: `docs/briefs/cw-text.md`. Branch `cw-text`, based on master 0d88318. Host only.

## Done

1. `firmware/cwtext/cwtext.{h,c}`: text to key events, send queue, presets, QRSS and DFCW, Koch, grading. Tests: `firmware/test/test_cwtext.c` (`make -C firmware test`).
2. `firmware/cwtext/ita2.{h,c}`: RTTY's ITA2 encoder, unshift on space as a setting; tested both ways against a decoder in the test.

## Next

Web app CW view (`web/cw.js`, demo echo, `web/index.html`), Node test, smoke check, docs.
