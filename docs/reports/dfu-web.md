# dfu-web: firmware updates over USB through the chip's ROM updater (WebUSB, DfuSe)

Brief `docs/briefs/dfu-web.md`, branch `dfu-web` from `1a251eb5`. No device; tested against a mock DfuSe device.

## Done
- `web/dfu.js` and `web/test/dfu.test.js` (12 tests, all pass): guards, layout check, image checks, write order, read-back, failures.

Next: the page (an "Update firmware" section, `web/dfu-ui.js`), then the full checks and this report.
