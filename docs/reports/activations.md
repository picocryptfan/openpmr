# activations: park and summit references, POTA export, self-spots, spot markers

Branch `activations` from `spots` 8fe9f81; fork untouched. Brief `docs/briefs/activations.md`.

- **1. Activation logging** (in progress): `web/log.js` refsOf, refFields, refText, potaFiles; `web/log-ui.js`, `web/index.html`, `web/spots-ui.js` (Log button).
- **2. Self-spot** (built): pota.app's SpotForm posts JSON to `https://api.pota.app/spot`. Preflight 3 Dec 2026 (OPTIONS, `Origin: https://example.org`, request method POST, request header content-type; no POST): 200, `Access-Control-Allow-Origin: *`, POST allowed. connect-src already had api.pota.app: unchanged.
- **Node:** before 156/156 (8fe9f81); after item 1, 161/161.
- **Next:** item 2 (self-spot), item 3 (markers).
