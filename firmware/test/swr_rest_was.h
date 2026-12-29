/* SPDX-License-Identifier: GPL-3.0-or-later
 * swr-rest: the calls of swr_rest_was.c, with a plain struct: the meters' own differ by the switch.
 */
#ifndef SWR_REST_WAS_H
#define SWR_REST_WAS_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float swr, fwd_w, rev_w, shown_w, fwd_x1_w, fwd_dbm, rev_dbm, trip_swr, trip_fwd_w, trip_fwd_x1_w;
    bool  fault, live;
} was_t;

was_t was_power(float f, float r, uint8_t null, uint8_t cpl, uint16_t trim, float kept_swr);
void  was_init(uint8_t model);
void  was_key(bool keyed, bool vu, uint32_t vu_hz);
bool  was_feed(uint16_t f, uint16_t r, uint8_t null, uint8_t cpl, uint16_t trim, uint16_t other);
was_t was_now(void);
#endif
