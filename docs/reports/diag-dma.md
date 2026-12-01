# diag-dma report

Branch `diag-dma`.

- 81b7e43: `diag` prints `panel DMA: runs N, fallbacks N, timed out N, waterfall lines N` (after the leds line, so the 20-line cap keeps it); fallbacks and timed-out runs are two entries in `PROBLEM_FIELDS`. A 21-word image is read when the symbol holds it, else 18, else 16; an older image gets `panel DMA: not in this image` as the last summary line (in the record, past the cap) and no problem.
- `--since FILE` with both reads holding `wf_lines`: `waterfall: R lines a second (a -> b in T s)`; the times are the two record file names' stamps (one-second resolution; the earlier file's own stamp); a falling count says the image restarted; a file name with no stamp says not worked out.
- Tests: test_dma_none_wrong, test_dma_fallback_and_timeout, test_dma_rate_and_older_image, test_diag_prints_dma_through_the_rig.
- Full suite on 81b7e43: 1 failed (test_diag_decodes_rx_settings: the older-image notice pushed the rx store line past the 20-line cap); the coordinator dropped that notice from the summary, diag tests 26 passed; the full suite runs at the merge check.
- Next: nothing.
