/* SPDX-License-Identifier: GPL-3.0-or-later
 * unknown-board: the TX policy glue (pmr171_txpolicy_glue.c, whole) over the board start-up finds, for
 * test_unknown_board.c. In a file of its own: its stub of the radio's state differs from the TX switch's. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "rfpath.h"
#include "rfp_relays.h"
#include "unkboard.h"
#include GLUE_SRC

struct stub_ts ts;
int Pmr171EepromCal_Loaded(void) { return 1; }
struct rfp_board pmr171_board = { RFP_BOARD_UNKNOWN, RFP_BOARD_UNKNOWN };
void RadioManagement_Pmr171TxRecheck(void) { }
static const BandInfo *set_bands[5][1];
const BandInfoSet bandInfos[] = { { set_bands[0], "R1+2+3" }, { set_bands[1], "Region 1" }, { set_bands[2], "Region 2" },
                                  { set_bands[3], "Region 3" }, { set_bands[4], "Thailand" } };
uint8_t bandinfo_idx;
BandInfo_c **bandInfo;
int unk_fails, unk_checks;
#define CHECK(x) do { unk_checks++; if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); unk_fails++; } } while (0)

/* the switch glue's, over our real tables: variant A as read, the model setting's default */
int Pmr171RfPath_Selection(uint32_t hz, uint8_t *bpf_entry, uint8_t *lpf)
{
    rfp_variant_t v;
    rfp_target_t t;
    if (rfp_variant_for(2u, 6u, pmr171_board.model, &v) != RFP_OK || rfp_target(hz, &v, 0, &t) != RFP_OK) return 0;
    *bpf_entry = t.bpf_entry;
    *lpf = t.lpf;
    return 1;
}

static void no_wait(unsigned ms) { (void)ms; CHECK(!"a relay pulse on an unknown board"); }

int unk_start(int forced, const rfp_board_inputs_t *read, uint8_t answer)
{
    rfp_board_inputs_t in = *read;
    expander_t ex, untouched;
    memset(&ex, 0, sizeof ex);
    untouched = ex;
    (void)(forced ? forced_rfp_board_identify : rfp_board_identify)(&in, &pmr171_board);
    if (rfp_board_known(&pmr171_board)) return 1;   /* the control: its relay start-up is test_expander's */
    /* no bus behind this expander: a write would end the test at once */
    CHECK((forced ? forced_rfp_relay_startup : rfp_relay_startup)(&ex, &in, &pmr171_board, no_wait) == EXP_OK);
    CHECK(!memcmp(&ex, &untouched, sizeof ex) && in.exp_failed == read->exp_failed);
    (void)(forced ? forced_rfp_relay_apply : rfp_relay_apply)(&ex, &in, answer, &pmr171_board);
    if (forced) {
        CHECK(!memcmp(&ex, &untouched, sizeof ex));
        CHECK(!forced_rfp_board_mismatch(&in));      /* never asked "Is this radio a PMR-171?" */
    }
    return rfp_board_known(&pmr171_board);
}

void unk_range(int range)
{
    static const uint8_t r[] = { TXP_RANGE_REGIONAL, TXP_RANGE_FILTERS, TXP_RANGE_WIDE };
    ts.configstore_in_use = CONFIGSTORE_IN_USE_FLASH;
    ts.tx_disable = 0;                               /* TX lock off */
    CHECK(Pmr171TxPolicy_SetRegion(TXP_REGION_US) == TXP_OK && Pmr171TxPolicy_SetTxRange(r[range]) == TXP_OK);
}

int unk_mode(int m)
{
    static const uint8_t d[] = { DEMOD_USB, DEMOD_CW, DEMOD_FM, DEMOD_DIGI, DEMOD_LSB, DEMOD_AM, DEMOD_SAM };
    return d[m];
}

void unk_receive(void)
{
    static const uint32_t hz[] = { 1000000u, 3600000u, 7100000u, 14200000u, 28500000u, 50100000u, 98000000u, 145000000u, 435000000u };
    for (size_t i = 0; i < sizeof hz / sizeof hz[0]; i++) {
        rfp_variant_t known, unknown;
        rfp_target_t a, b;
        memset(&a, 0, sizeof a);
        memset(&b, 0, sizeof b);
        CHECK(rfp_variant_for(2u, 6u, 6u, &known) == RFP_OK && rfp_variant_for(2u, 6u, RFP_BOARD_UNKNOWN, &unknown) == RFP_OK);
        CHECK(rfp_target(hz[i], &known, 0, &a) == RFP_OK && rfp_target(hz[i], &unknown, 0, &b) == RFP_OK);
        CHECK(a.bpf_entry == b.bpf_entry && a.lpf == b.lpf);
    }
}
