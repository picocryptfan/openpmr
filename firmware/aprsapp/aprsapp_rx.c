/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: a received AX.25 frame filed in the APRS app's store (aprsapp_rx.h). */
#include "aprsapp_rx.h"
#include <string.h>
#include "aprs.h"
#include "ax25.h"
#ifdef PMR171_DEV_PEEK
#include "devpeek.h"
#endif

int aa_rx(aa_store_t *a, const uint8_t *frame, size_t n, const char *mycall, uint32_t now)
{
    static struct ax25_frame f;
    static struct aprs_pos p;
    static struct aprs_msg m;
#ifdef PMR171_DEV_PEEK
    DPK_NO(f); DPK_NO(p); DPK_NO(m);            /* an opened message */
#endif
    if (!ax25_decode(frame, n, &f) || f.control != 0x03u || !f.has_pid || f.pid != 0xF0u || f.info_len == 0u)
        return AA_RX_NONE;
    char call[12], path[AA_PATH];
    ax25_addr_format(&f.src, call, sizeof call);
    ax25_path_format(&f, path, sizeof path);
    a->frames++;
    const uint8_t *i = f.info;
    const size_t k = f.info_len;
    if (aprs_pos_parse(i, k, &p)) {
        aa_heard(a, call, &p.lat, &p.lon, p.table, p.code, p.comment[0] ? p.comment : NULL, path, now);
        return AA_RX_POSITION;
    }
    if (i[0] == '>') {                      /* a status: its text, after a DDHHMMz time stamp when there is one */
        char t[AA_COMMENT];
        size_t s = (k >= 8u && i[7] == 'z') ? 8u : 1u, c = k > s ? k - s : 0u;
        if (c >= sizeof t) c = sizeof t - 1u;
        memcpy(t, i + s, c);
        t[c] = 0;
        aa_heard(a, call, NULL, NULL, 0, 0, t, path, now);
        return AA_RX_STATUS;
    }
    aa_heard(a, call, NULL, NULL, 0, 0, NULL, path, now);
    if (aprs_msg_parse(i, k, &m)) {
        if (m.kind != APRS_MSG_TEXT) return AA_RX_OTHER;   /* an ack or a rej: nothing to show yet */
        return aa_message(a, call, m.to, m.text, m.id, mycall, now) == 1 ? AA_RX_MESSAGE : AA_RX_OTHER;
    }
    return AA_RX_OTHER;                     /* Mic-E, objects, weather and the rest: the station listed, no position */
}
