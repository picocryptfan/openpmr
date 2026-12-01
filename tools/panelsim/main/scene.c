/*  panelsim ui scenes: what the apps, text and FT8 screens read from code the host
 *  lacks (the link state, the FT8 decoder's list and clock), set by sim_main.c.
 *
 *  Licence: GNU GPLv3
 */
#include <string.h>
#include "uhsdr_board.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_bt_glue.h"
#include "pmr171_ft8_glue.h"
#include "fx.h"
#include "pmr171_cat_glue.h"
#include "pmr171_gps_glue.h"

uint32_t sim_ms;
uint8_t sim_link_bits[2];   /* port 0 USB, 1 Bluetooth: 1 a session, 2 in control, 4 asking */
uint32_t sim_utc_ms = 12u * 3600000u + 34u * 60000u + 7500u;   /* 12:34:07.5, an even slot */

int Pmr171Oproto_LinkState(int port, const char **client) { if (client) *client = NULL; return sim_link_bits[port & 1]; }
int Pmr171Oproto_PanelKey(int allow) { (void)allow; return 0; }
int Pmr171Bt_MicAsking(void) { return 0; }

static struct fx_decode dec[6];
static const struct { const char *t; int snr; int hz; } made[] = {
    { "CQ Q1ABC AA11", -8, 1240 }, { "Q1ABC Q2DEF BB22", -12, 1240 }, { "CQ DX Q3GHI CC33", -4, 2105 },
    { "Q4JKL Q5MNO -15", -17, 840 }, { "CQ Q6PQR DD44", -2, 1710 }, { "Q9YOU Q1ABC R-09", -6, 1240 } };
const struct fx_decode *Pmr171Ft8_Decodes(int *n, uint32_t *gen)
{
    for (int i = 0; i < 6; i++)
    {
        memset(&dec[i], 0, sizeof dec[i]);
        strncpy(dec[i].text, made[i].t, FX_TEXT_LEN - 1);
        dec[i].snr = (int8_t)made[i].snr;
        dec[i].hz = (uint16_t)made[i].hz;
    }
    *n = 6;
    *gen = 1;
    return dec;
}
uint8_t Pmr171Ft8_State(uint8_t *clock, uint32_t *utc_ms_of_day, uint32_t *slice_cycles)
{
    if (clock) *clock = 1;
    if (utc_ms_of_day) *utc_ms_of_day = sim_utc_ms;
    if (slice_cycles) *slice_cycles = 0;
    return 1;
}
uint8_t pmr171_ft8_mode;

/* the key map's panels and SET's clock row */
int32_t Pmr171Cat_RxGet(int c) { (void)c; return 0; }
void Pmr171Cat_RxSet(int c, int32_t v) { (void)c; (void)v; }
int32_t Pmr171Cat_CwGet(int c) { (void)c; return 0; }
void Pmr171Cat_CwSet(int c, int32_t v) { (void)c; (void)v; }
int UiDriver_Pmr171Action(int action) { (void)action; return 0; }
uint8_t pmr171_gps_clock;
