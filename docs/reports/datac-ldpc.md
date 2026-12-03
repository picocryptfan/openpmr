# datac-ldpc: our int16 LDPC decoder for the data modes (ARQ design job 2, first part)

Branch `datac-ldpc` (main), from master 21bb38d; the fork unchanged. Written by the agent, running record.

## The decoder (d9081c8)
`firmware/datac/ldpc16.c`, `.h`: layered normalized min-sum, one parity-check row a layer, int16 messages (an LLR of 1.0 is 16), one C2V message an edge and one APP value a sent bit in the caller's memory (`ldpc16_work_bytes`), no malloc. codec2's own `H_rows` const arrays read in place; the staircase parity part implied, not stored. Known bits of the shortened modes (DATAC4, DATAC13) carry no message and no APP: a sign only. Early stop when every check holds (checked before the first iteration too), cap `LDPC16_ITER_CAP` 50. Normalized, not offset: these rows hold 4 to 14 bits, and min-sum's overstatement grows with the degree; the scale is tuned a code.

## Next
Item 2 (the comparison table) running.
