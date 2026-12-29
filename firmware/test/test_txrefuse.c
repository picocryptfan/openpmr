/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host self-tests for the key-up refusal table (txrefuse, tx-indicator): every
 * reason has a text that fits the message line and a PTT_STATE code of its own,
 * and every TX policy and TX protection refusal maps to one. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "txrefuse.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

/* fix-328: the codes from 48 that docs/protocol.md names in PTT_STATE's third byte:
 * "48 broadcast FM open", then each ", NN " up to " A key-up refused".  1 found, -1 not. */
static int docs_codes(uint8_t in[256])
{
    FILE *f = fopen("../docs/protocol.md", "r");
    if (!f)
        f = fopen("docs/protocol.md", "r");
    if (!f)
        return -1;
    static char line[32768];
    int found = -1;
    while (fgets(line, sizeof line, f)) {
        const char *a = strstr(line, "48 broadcast FM open");
        if (!a)
            continue;
        const char *e = strstr(a, " A key-up refused");
        if (!e)
            break;
        in[48] = 1;
        found = 1;
        for (const char *p = a; p < e; p++) {
            if (p[0] == ',' && p[1] == ' ' && p[2] >= '0' && p[2] <= '9') {
                char *q;
                const long v = strtol(p + 2, &q, 10);
                if (*q == ' ' && v >= 48 && v < 256)
                    in[v] = 1;
            }
        }
        break;
    }
    fclose(f);
    return found;
}

int main(void)
{
    uint8_t seen[256] = { 0 };
    for (int r = TXR_NONE + 1; r < TXR_COUNT; r++) {
        const char *t = txr_text((txr_reason_t)r);
        if (r > TXR_TUNER_RELAYS && !t[0]) {   /* fix-328: a gap, a code another branch holds */
            CHECK(txr_wire((txr_reason_t)r) == 0 && !txr_screen((txr_reason_t)r));
            continue;
        }
        CHECK(t[0] != 0);
        CHECK(strlen(t) <= TXR_TEXT_MAX);
        CHECK(!strncmp(t, "TX off: ", 8) || !strcmp(t, "TX lock is on"));
        const uint8_t w = txr_wire((txr_reason_t)r);
        CHECK(w != 0);
        CHECK(w != (uint8_t)TXP_RESULT_COUNT);   /* 17 stays "no TX check reason" */
        CHECK(!seen[w]);
        seen[w] = 1;
        for (int q = TXR_NONE + 1; q < r; q++)
            CHECK(strcmp(t, txr_text((txr_reason_t)q)) != 0);   /* each text says one thing */
    }
    CHECK(txr_text(TXR_NONE)[0] == 0 && txr_wire(TXR_NONE) == 0 && !txr_screen(TXR_NONE));
    {   /* fix-328: every code from 48 is in docs/protocol.md, and the docs name no other */
        uint8_t in_docs[256] = { 0 };
        CHECK(docs_codes(in_docs) == 1);
        for (int w = 48; w < 256; w++)
            if (seen[w] != in_docs[w]) {
                printf("code %d: firmware %d, docs/protocol.md %d\n", w, seen[w], in_docs[w]);
                fails++;
            }
        CHECK(txr_wire(TXR_TUNER_RELAYS) == 63 && txr_wire(TXR_CAT_IDLE) == 69 && txr_wire(TXR_VU_MODE) == 70);
    }
    CHECK(txr_text(TXR_COUNT)[0] == 0 && txr_wire(TXR_COUNT) == 0 && !txr_screen(TXR_COUNT));
    /* the TX policy: the same numbers, so PTT_STATE's code is the txp_result_t the app knows */
    CHECK(txr_from_txp(TXP_OK) == TXR_NONE);
    CHECK(txr_from_txp(TXP_RESULT_COUNT) == TXR_NONE);
    CHECK(txr_from_txp(TXP_REFUSED_VU_MODE) == TXR_VU_MODE && txr_wire(TXR_VU_MODE) == (int)TXP_REFUSED_VU_MODE);   /* vu-join: sent as it is */
    CHECK(txr_from_txp(TXP_REFUSED_SPUR) == TXR_SPUR && txr_wire(TXR_SPUR) == (int)TXP_REFUSED_SPUR);   /* vu-2m-fix: 76 the same */
    for (int p = TXP_OK + 1; p < TXP_RESULT_COUNT; p++) {
        const txr_reason_t r = txr_from_txp((txp_result_t)p);
        CHECK(r != TXR_NONE);
        CHECK(txr_wire(r) == p);
        CHECK(txr_screen(r));   /* nothing else shows a policy refusal */
    }
    CHECK(!strcmp(txr_text(txr_from_txp(TXP_REFUSED_TX_LOCK)), "TX lock is on"));
    CHECK(!strcmp(txr_text(txr_from_txp(TXP_REFUSED_REGION_BAND)), "TX off: outside your TX range"));
    /* the TX protection: 32 + its reason; its own message is on the screen already */
    CHECK(txr_from_txpr(TXPR_OK) == TXR_NONE);
    CHECK(txr_from_txpr(TXPR_REASON_COUNT) == TXR_NONE);
    for (int p = TXPR_OK + 1; p < TXPR_REASON_COUNT; p++) {
        const txr_reason_t r = txr_from_txpr((txpr_reason_t)p);
        if (p > TXPR_WATT_HIGH) {   /* pa-derate: 33-47 are full: a later reason takes the next code from 48 up */
            CHECK(r > TXR_TUNER_RELAYS && r < TXR_COUNT && txr_wire(r) == TXR_WIRE_OTHER + (r - TXR_FM_OPEN));
        } else {
            CHECK(r >= TXR_VSWR_HIGH && r <= TXR_WATT_HIGH);
            CHECK(txr_wire(r) == TXR_WIRE_PROTECT + p);
        }
        CHECK(!txr_screen(r));
    }
    /* pa-derate: the duty budget's refusal, 64, the protection's strip shows "NO TX: DUTY LIMIT, PA COOLING" */
    CHECK(txr_from_txpr(TXPR_NO_POWER) == TXR_NO_POWER && txr_wire(TXR_NO_POWER) == 77 && !txr_screen(TXR_NO_POWER));
    CHECK(!strcmp(txr_text(TXR_NO_POWER), "TX off: no power measured"));
    CHECK(txr_from_txpr(TXPR_VU_LOW) == TXR_VU_LOW && txr_wire(TXR_VU_LOW) == 79 && !txr_screen(TXR_VU_LOW) && !strcmp(txr_text(TXR_VU_LOW), "TX off: too little power here"));   /* vu-join */
    CHECK(txr_wire(TXR_IMAGE_CUT) == 78 && !strcmp(txr_text(TXR_IMAGE_CUT), "TX off: firmware not complete") && txr_screen(TXR_IMAGE_CUT));   /* join-6 */
    CHECK(txr_from_txpr(TXPR_PA_DUTY) == TXR_PA_DUTY && txr_wire(TXR_PA_DUTY) == 66 && !txr_screen(TXR_PA_DUTY));
    CHECK(!strcmp(txr_text(TXR_PA_DUTY), "TX off: duty limit, PA cooling"));
    CHECK(txr_from_txpr(TXPR_TOT) == TXR_TOT && txr_from_txpr(TXPR_NO_SWR) == TXR_NO_SWR);
    /* txswitch's refusal: 45 on the wire, the protection's strip shows "NO TX: TX VALUES NOT KNOWN" */
    CHECK(txr_from_txpr(TXPR_TX_NOT_KNOWN) == TXR_TX_NOT_KNOWN && txr_wire(TXR_TX_NOT_KNOWN) == 45);
    CHECK(!strcmp(txr_text(TXR_TX_NOT_KNOWN), "TX off: TX values not known") && !txr_screen(TXR_TX_NOT_KNOWN));
    /* no TX path known at the frequency (tx-split): 46, the strip shows "NO TX: TX PATH NOT KNOWN HERE" */
    CHECK(txr_from_txpr(TXPR_TX_PATH_UNKNOWN) == TXR_TX_PATH_UNKNOWN && txr_wire(TXR_TX_PATH_UNKNOWN) == 46);
    CHECK(!strcmp(txr_text(TXR_TX_PATH_UNKNOWN), "TX off: TX path not known here") && !txr_screen(TXR_TX_PATH_UNKNOWN));
    /* the watt limit's trip (power-limit): 47, the protection's own two-line message is on the screen */
    CHECK(txr_from_txpr(TXPR_WATT_HIGH) == TXR_WATT_HIGH && txr_wire(TXR_WATT_HIGH) == 47);
    CHECK(!strcmp(txr_text(TXR_WATT_HIGH), "TX off: over the watt limit") && !txr_screen(TXR_WATT_HIGH));
    CHECK(txr_wire(TXR_FM_OPEN) == 48);
    /* txif-import: the TX IF not known, 56 on the wire, its own text on the screen (no protection strip) */
    CHECK(txr_wire(TXR_TX_IF_UNKNOWN) == 56 && !strcmp(txr_text(TXR_TX_IF_UNKNOWN), "TX off: TX IF not known")
          && txr_screen(TXR_TX_IF_UNKNOWN));   /* the other refusals keep their codes */
    /* the rest from 48 */
    CHECK(txr_wire(TXR_FM_OPEN) == 48 && txr_wire(TXR_CRYPT) == 53);
    CHECK(txr_wire(TXR_TUNER_RELAYS) == 63 && !strcmp(txr_text(TXR_TUNER_RELAYS), "TX off: tuner relays unknown")
          && txr_screen(TXR_TUNER_RELAYS));   /* relay-gate */
    CHECK(txr_wire(TXR_TUNER_PINS) == 65 && !strcmp(txr_text(TXR_TUNER_PINS), "TX off: relay pins mismatch")
          && txr_screen(TXR_TUNER_PINS));   /* relay-follow-2 */
    CHECK(txr_wire(TXR_RESCUE_START) == 72 && !strcmp(txr_text(TXR_RESCUE_START), "TX off: crashed, turn off and on")
          && txr_screen(TXR_RESCUE_START));   /* boot-rescue */
    CHECK(txr_screen(TXR_FM_OPEN) && txr_screen(TXR_FREQ) && txr_screen(TXR_TX_DISABLED) && txr_screen(TXR_BUSY));
    CHECK(!txr_screen(TXR_HOP) && !txr_screen(TXR_CRYPT));
    /* tx-fix-2: a TX switching step failed at key-up: 54, on the screen */
    CHECK(txr_wire(TXR_SWITCH_FAILED) == 54 && txr_screen(TXR_SWITCH_FAILED)
          && !strcmp(txr_text(TXR_SWITCH_FAILED), "TX off: TX switching failed"));
    CHECK(txr_wire(TXR_UNKEY_FAILED) == 55 && txr_screen(TXR_UNKEY_FAILED)
          && !strcmp(txr_text(TXR_UNKEY_FAILED), "TX off: unkey failed, restart"));
    /* tx-vu: VHF/UHF's drive and FM from 28 MHz not known: 57 and 58, their own text on the screen */
    CHECK(txr_wire(TXR_VU_UNKNOWN) == 57 && !strcmp(txr_text(TXR_VU_UNKNOWN), "TX off: V/UHF drive not known")
          && txr_screen(TXR_VU_UNKNOWN));
    CHECK(txr_wire(TXR_FM_HI_UNKNOWN) == 58 && !strcmp(txr_text(TXR_FM_HI_UNKNOWN), "TX off: FM direct path not known")
          && txr_screen(TXR_FM_HI_UNKNOWN));
    /* tx-vu-2: the band's meter factors not the unit's own: 59, its own text */
    CHECK(txr_wire(TXR_PWR_CAL_UNKNOWN) == 59 && !strcmp(txr_text(TXR_PWR_CAL_UNKNOWN), "TX off: meter cal not known"));
    /* dead-settings: CW practice on: 60, its own text */
    CHECK(txr_wire(TXR_PRACTICE) == 60 && !strcmp(txr_text(TXR_PRACTICE), "TX off: CW practice"));
    CHECK(txr_wire(TXR_FM_PATH_MOVE) == 67 && !strcmp(txr_text(TXR_FM_PATH_MOVE), "TX off: FM path changes here") && txr_screen(TXR_FM_PATH_MOVE));   /* fix-318-3 */
    CHECK(txr_wire(TXR_FM_IQ_UNKNOWN) == 68 && !strcmp(txr_text(TXR_FM_IQ_UNKNOWN), "TX off: FM IF path not known") && txr_screen(TXR_FM_IQ_UNKNOWN));   /* fix-318-4 */
    CHECK(txr_wire(TXR_CHAN_TX_OFF) == 64 && !strcmp(txr_text(TXR_CHAN_TX_OFF), "TX off: set off for channel") && txr_screen(TXR_CHAN_TX_OFF));
    CHECK(txr_wire(TXR_FDV_SHUT) == 75 && !strcmp(txr_text(TXR_FDV_SHUT), "TX off: 700D shut, use 1600")
          && txr_screen(TXR_FDV_SHUT));   /* flash-700d */
    CHECK(txr_wire(TXR_TUNER_WAIT) == 62 && !strcmp(txr_text(TXR_TUNER_WAIT), "TX off: tuner relays busy") && txr_screen(TXR_TUNER_WAIT));
    /* fix-333-2: V/UHF in a mode other than FM: 70 (TXR_AT: master's relay-gate holds 63), its own text */
    CHECK(txr_wire(TXR_VU_MODE) == 70 && !strcmp(txr_text(TXR_VU_MODE), "TX off: FM only on this band") && txr_screen(TXR_VU_MODE));
    /* sweep-split: the SWR sweep with split on, 71, on the screen; 63 and 70 keep their codes */
    CHECK(txr_wire(TXR_SWEEP_SPLIT) == 71 && !strcmp(txr_text(TXR_SWEEP_SPLIT), "TX off: turn split off to sweep")
          && txr_screen(TXR_SWEEP_SPLIT) && txr_wire(TXR_TUNER_RELAYS) == 63 && txr_wire(TXR_VU_MODE) == 70);
    CHECK(txr_wire(TXR_PATH_MISMATCH) == 61 && !strcmp(txr_text(TXR_PATH_MISMATCH), "TX off: band filter not set"));
    /* cat-tx-idle: a quiet USB FT-817 CAT key-up: 69, its own text on the screen */
    CHECK(txr_wire(TXR_CAT_IDLE) == 69 && !strcmp(txr_text(TXR_CAT_IDLE), "TX off: no CAT poll for 120 s")
          && txr_screen(TXR_CAT_IDLE));
    CHECK(txr_wire(TXR_PTT_LATE) == 73 && !strcmp(txr_text(TXR_PTT_LATE), "TX off: PTT on came too late")
          && txr_screen(TXR_PTT_LATE));   /* fix-376 */
    /* spur-guard: 76, and its bands to the hertz */
    CHECK(txr_wire(TXR_SPUR) == 76 && !strcmp(txr_text(TXR_SPUR), "TX off: stray signals, 10/6/2 m") && txr_screen(TXR_SPUR));
    {
        static const struct { uint32_t hz; int in; } b[] = {
            { 0u, 0 }, { 27999000u, 0 }, { 27999999u, 0 }, { 28000000u, 1 }, { 28500000u, 1 }, { 29700000u, 1 },
            { 29700001u, 0 }, { 29701000u, 0 }, { 49999000u, 0 }, { 49999999u, 0 }, { 50000000u, 1 },
            { 54000000u, 1 }, { 54000001u, 0 }, { 54001000u, 0 }, { 143999999u, 0 }, { 144000000u, 1 },
            { 145500000u, 1 }, { 148000000u, 1 }, { 148000001u, 0 }, { 446000000u, 0 } };
        for (unsigned i = 0; i < sizeof b / sizeof b[0]; i++)
            CHECK(txr_spur(b[i].hz) == b[i].in && txr_spur_shut(b[i].hz) == (b[i].in && b[i].hz > 100000000u));
    }
    /* vu-2m-numbers: 70 cm's two causes, each its own code and words */
    CHECK(txr_wire(TXR_VU_MIC) == 80 && !strcmp(txr_text(TXR_VU_MIC), "TX off: 70 cm needs mic audio") && txr_screen(TXR_VU_MIC));
    CHECK(txr_wire(TXR_VU_NARROW) == 81 && !strcmp(txr_text(TXR_VU_NARROW), "TX off: 70 cm: narrow FM only") && txr_screen(TXR_VU_NARROW));
    /* vu-watts-3: the Watt protection under what V/UHF needs: both figures, never a need rounded down to the limit */
    CHECK(txr_wire(TXR_VU_REST) == 85 && txr_screen(TXR_VU_REST) && !strcmp(txr_text(TXR_VU_REST), "TX off: meter not ready, wait") && txr_wire((txr_reason_t)TXR_AT(84)) == 0);
    CHECK(txr_wire(TXR_VU_WATT) == 83 && txr_screen(TXR_VU_WATT) && !strcmp(txr_text(TXR_VU_WATT), "TX off: watt limit too low here"));
    txr_vu_watt(1u, 3.0f);  CHECK(!strcmp(txr_text(TXR_VU_WATT), "TX off: watt limit 1W, needs 3W"));
    txr_vu_watt(3u, 3.86f); CHECK(!strcmp(txr_text(TXR_VU_WATT), "TX off: watt limit 3W, needs 4W") && strlen(txr_text(TXR_VU_WATT)) <= TXR_TEXT_MAX);
    txr_vu_watt(3u, 3.04f); CHECK(!strcmp(txr_text(TXR_VU_WATT), "TX off: watt limit 3W, needs 4W"));
    /* ft8-stall-3: keyed or tuning, each source alone, and none */
    {
        txr_keyed_t k = { 0 };
        CHECK(!txr_keyed(&k));
        uint8_t *f[] = { &k.tx, &k.ptt_req, &k.cat_ptt, &k.link_ptt, &k.bt_ptt, &k.vox, &k.keyer, &k.tune };
        for (unsigned i = 0; i < sizeof f / sizeof f[0]; i++) {
            *f[i] = 1;
            CHECK(txr_keyed(&k));
            *f[i] = 0;
        }
        /* review-176 3: a key-up asked but not yet switched (the pass before TX) is keyed */
        k.ptt_req = 1;
        CHECK(txr_mode_busy(txr_keyed(&k), 3u, 1u));
    }
    /* a decoder start: keyed, a new mode refused; a stop and the open mode go through; receive, all go through */
    CHECK(txr_mode_busy(1, 1u, 0u) && txr_mode_busy(1, 3u, 1u) && txr_mode_busy(1, 6u, 3u));
    CHECK(!txr_mode_busy(1, 0u, 1u) && !txr_mode_busy(1, 1u, 1u) && !txr_mode_busy(1, 0u, 0u));
    CHECK(!txr_mode_busy(0, 1u, 0u) && !txr_mode_busy(0, 3u, 1u));
    /* a band move: keyed, another band refused, the same band goes on; receive, both go on */
    CHECK(txr_band_busy(1, 0) && !txr_band_busy(1, 1) && !txr_band_busy(0, 0) && !txr_band_busy(0, 1));
    printf("test_txrefuse: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
