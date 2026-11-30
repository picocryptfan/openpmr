/* The FT8/FT4 candidate search in slices: ft8_lib's ftx_find_candidates (MIT, Karlis Goba),
 * the same sync scores, heap and order, a bounded number of grid rows a call, so a main-loop
 * pass never runs the whole search. A row is one (time_sub, freq_sub, time_offset) with all
 * its frequency offsets: FT8 at time_osr 2, freq_osr 2 has 120 rows. */
#ifndef FX_SEARCH_H
#define FX_SEARCH_H
#include <stdbool.h>
#include "ft8/decode.h"

struct fx_search { int ts, fs, to, n; bool started; };

void fx_search_init(struct fx_search *s);
/* up to rows rows into heap (room for max_cand); -1 while rows are left, else the
 * candidates found, sorted best first as ftx_find_candidates leaves them */
int fx_search_step(struct fx_search *s, const ftx_waterfall_t *wf, int max_cand, ftx_candidate_t heap[],
                   int min_score, int rows);
#endif
