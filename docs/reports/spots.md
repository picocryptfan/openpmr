# spots: POTA, SOTA and WWFF spots in the web app (roadmap 86)

Branch `spots`, from master 4e4f2a5. Checked 3 Dec 2026 with GET only, an `Origin: https://example.org` header, no sign-in.

## 1. Can the page reach them
- POTA: `https://api.pota.app/spot/activator` (the list pota.app's spots page reads), `Access-Control-Allow-Origin: *`. Page.
- WWFF: `https://spots.wwff.co/static/spots.json`, `Access-Control-Allow-Origin: *`. Page.
- SOTA: `api2.sota.org.uk/api/spots/...` now answers one "deprecated" record; `api-db2.sota.org.uk` gives the same record, CORS `*`. Its terms (`https://api-db2.sota.org.uk/docs`) ask each developer to join the SOTA reflector's API-consumers group, name a point of contact, and write no code with AI. Left out of this job: it needs the owner (join and agree, or not), then a person-written parser.

## Next
- Item 2, the spots page (`web/spots.js`, `web/spots-ui.js`).
