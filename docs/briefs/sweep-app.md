# sweep-app: the app's SWR sweep page shows the radio's own sweep

After `sweep-fix` (`docs/reports/sweep-fix.md`). Today the page (`web/sweep.js`, `web/sweep-ui.js`) opens a CSV file or draws stand-in data: no protocol message starts a sweep or carries its points.

1. Protocol: start (the band's two edges), stop, and a pushed state: running or why it ended, the step and watts, points done of the total, then frequency and SWR a point, the flat-curve mark (`sws_flat`). Message numbers come from the coordinator's list, never the next free one.
2. Radio: the glue calls `Pmr171SwrSweep_Start` and nothing else keys. Only a link that may transmit can start it, under the same checks as TUNE from a link. Any PTT off or a lost link ends it.
3. App: one press sweeps the band the radio is on and draws the curve point by point; a second press stops. Every refusal shows the radio's words. The stand-in button goes behind the demo.
4. Tests: the protocol's golden files both ways, a link without TX rights refused, a link lost mid-sweep unkeys, the page on a pretend radio. Manual `08-the-app.md`.

An independent transmit review before the merge: this lets a program key the radio.
