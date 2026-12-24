/* fix-26-7: see rfp_relays.h. */
#include "rfp_relays.h"

expander_status_t rfp_relay_startup(expander_t *ex, rfp_board_inputs_t *in, rfp_board_t *b, void (*wait_ms)(unsigned ms))
{
    if (!ex || !in || !b)
        return EXP_BADARG;
    if (!rfp_board_known(b))
        return EXP_OK;                                    /* unknown board: nothing pulsed, relays not known */
    const expander_status_t s = expander_relay_startup(ex, expander_relay_wiring(b->model, b->a), wait_ms);
    if (s == EXP_IO) {
        in->exp_failed |= (uint8_t)(1u << EXP_ROW_STROBE);
        (void)rfp_board_identify(in, b);
    }
    return s;
}

int rfp_relay_apply(expander_t *ex, const rfp_board_inputs_t *in, uint8_t answer, rfp_board_t *b)
{
    const int r = rfp_board_apply(in, answer, b);
    if (ex && b && rfp_board_known(b))
        expander_relay_use(ex, expander_relay_wiring(b->model, b->a));
    return r;
}
