/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's VOX glue (pmr171_vox_glue.c, included whole),
 * built as is and with -DPMR171_RX_ONLY.  The TX request entry is a stub that
 * does what RadioManagement_Request_TxOn does in each build: under
 * -DPMR171_RX_ONLY it refuses and takes no request (radio_management.c,
 * Pmr171TxPolicy_RxOnlyRefuse); otherwise it sets ts.ptt_req, which the main
 * loop's PTT handler (here loop()) turns into TX.
 */
#include <stdio.h>
#include GLUE_SRC

struct stub_ts ts;
static int fails, requests, refused, offs;
static uint32_t pkts;
static int16_t amp;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

uint32_t UsbdAudio_OutPackets(void) { return pkts; }
uint8_t UsbdAudio_OutUp(void) { return 1; }
uint16_t UsbdAudio_OutRecent(int16_t *dst, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++) dst[i] = (int16_t)(i & 1 ? -amp : amp);
    return n;
}
bool RadioManagement_IsTxDisabled(void) { return ts.tx_disable != 0; }
static int in_vox, plain;   /* keyup-exp-3: VOX keys through its own entry (the stock's PTT source 2) */
void RadioManagement_Request_TxOn(void)
{
    if (!in_vox) plain++;
    requests++;
#ifdef PMR171_RX_ONLY
    refused++;
#else
    ts.ptt_req = true;
#endif
}
void RadioManagement_Request_TxOnVox(void) { in_vox = 1; RadioManagement_Request_TxOn(); in_vox = 0; }
void RadioManagement_Request_TxOff(void) { offs++; ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; }
const BandInfo *RadioManagement_GetBand(uint32_t hz) { (void)hz; return NULL; }
bool RadioManagement_IsGenericBand(const BandInfo *b) { (void)b; return true; }

/* n ticks of 10 ms with pk USB packets each, then the PTT handler */
static void loop(int n, uint32_t pk)
{
    while (n--) {
        pkts += pk;
        Pmr171Vox_Tick();
        if (ts.ptt_req) { ts.ptt_req = false; ts.txrx_mode = TRX_MODE_TX; }
    }
}

static void off_on(void)
{
    pmr171_vox_en = 0; loop(1, 10); pmr171_vox_en = 1;
}

int main(void)
{
    (void)refused;
    CHECK(pmr171_vox_threshold == 10, "default threshold %u", pmr171_vox_threshold);
    ts.tx_audio_source = TX_AUDIO_DIG;
    pmr171_vox_en = 1;
    amp = 32000;                                 /* about -0.2 dBFS peak */
    loop(300, 10);
#ifdef PMR171_RX_ONLY
    CHECK(requests == 1 && refused == 1, "rx-only: asked once, refused (%d)", requests);
    CHECK(ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req && !Pmr171Vox_Holding(), "rx-only: never keys");
    CHECK(Pmr171Vox_Locked(), "rx-only: locked after the refusal");
    amp = 0; loop(100, 10); amp = 32000; loop(300, 10);
    CHECK(requests == 1 && ts.txrx_mode != TRX_MODE_TX, "rx-only: a gap does not ask again");
    off_on(); loop(300, 10);
    CHECK(requests == 2 && refused == 2 && ts.txrx_mode != TRX_MODE_TX, "rx-only: off and on asks once more, refused");
#else
    CHECK(requests == 1 && ts.txrx_mode == TRX_MODE_TX && Pmr171Vox_Holding(), "keyed (%d)", requests);
    amp = 0; loop(100, 10);
    CHECK(offs == 1 && ts.txrx_mode == TRX_MODE_RX && !Pmr171Vox_Locked(), "released after the hang");
    amp = 2000; loop(100, 10);                   /* -24 dBFS peak reads 6: under 10 */
    CHECK(requests == 1, "under the default threshold: no key");
    amp = 4000; loop(100, 10);                   /* -18 dBFS peak reads 12 */
    CHECK(requests == 2 && ts.txrx_mode == TRX_MODE_TX, "over the default threshold: keyed");
    ts.txrx_mode = TRX_MODE_RX;                  /* the TX timer ends TX */
    loop(10, 10); amp = 0; loop(1000, 0); amp = 32000; loop(300, 10);
    CHECK(requests == 2 && ts.txrx_mode == TRX_MODE_RX && Pmr171Vox_Locked(), "TOT: locked through a 10 s gap");
    off_on(); loop(10, 10);
    CHECK(requests == 3 && ts.txrx_mode == TRX_MODE_TX, "TOT: off and on keys");
    amp = 0; loop(100, 10);
#endif
    ts.tx_disable = 1;                           /* TX lock: the glue asks nothing */
    off_on(); amp = 32000; loop(300, 10);
    CHECK(ts.txrx_mode != TRX_MODE_TX && Pmr171Vox_Locked(), "TX lock: never keys, locked");
    CHECK(plain == 0, "VOX keyed through Request_TxOn %d times, not Request_TxOnVox", plain);
    printf("test_vox_glue%s: %s\n",
#ifdef PMR171_RX_ONLY
           "_rx",
#else
           "",
#endif
           fails ? "FAILED" : "ok");
    return fails != 0;
}
