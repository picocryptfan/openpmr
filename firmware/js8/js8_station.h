/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8 on the radio alone: band activity, heard heartbeats and the inbox of
 * directed messages to us, in fixed tables; the heartbeat and the automatic
 * replies, each a setting, all off by default because each one keys the
 * radio with nobody at it. Nothing here sends: a reply or heartbeat is text
 * handed back for js8_build and the TX check. */
#ifndef JS8_STATION_H
#define JS8_STATION_H
#include "js8_msg.h"

#define JS8_ACT_N   40
#define JS8_HB_N    20
#define JS8_INBOX_N 16
enum js8_auto { JS8_A_SNR = 1, JS8_A_GRID = 2, JS8_A_INFO = 4, JS8_A_STATUS = 8, JS8_A_HEARING = 16, JS8_A_ACK = 32, JS8_A_QUERY = 64 };

struct js8_settings {
    bool     heartbeat;      /* ours off; JS8Call's own start state not checked */
    uint16_t hb_minutes;     /* ours 30; JS8Call's default not checked */
    uint8_t  autoreply;      /* enum js8_auto bits, ours 0; JS8Call: AUTO on at startup (AutoreplyOnAtStartup true) */
    char     info[40], status[40];
};
struct js8_heard { char call[JS8_CALL_LEN]; char grid[5]; int8_t snr; uint16_t hz; int64_t last_ms; uint8_t sub; /* enum js8_sub: the speed it was heard on last */ };
struct js8_mail  { char from[JS8_CALL_LEN]; int cmd; char text[JS8_TEXT_LEN]; int64_t t_ms; bool lost; };
struct js8_station {
    char mycall[JS8_CALL_LEN], mygrid[7];
    struct js8_settings set;
    struct js8_heard act[JS8_ACT_N]; int nact;
    struct js8_heard hb[JS8_HB_N];   int nhb;
    struct js8_mail inbox[JS8_INBOX_N]; int ninbox;
    uint32_t inbox_dropped;          /* full: the oldest goes, or for a message with a part missing the oldest such one; counted here */
    int64_t last_hb_ms;
};
void js8_station_init(struct js8_station *st, const char *mycall, const char *mygrid);
/* a joined message heard at t_ms; 1 with a reply text in reply when an
 * automatic reply is set for it, else 0 */
int  js8_station_heard(struct js8_station *st, const struct js8_msg *m, int64_t t_ms, char *reply, size_t rmax);
/* whom an automatic reply went to in the last 5 minutes (sec-fixes-1). Kept apart from the station, which every
 * start of JS8 clears. ok: no reply went to call in that time and there is room to remember one; a full table
 * says no, and forgets nobody early. sent: one goes to call now. ms: a tick that only goes on. The operator's
 * own sends never ask. Kept by base call: K1ABC, K1ABC/P and VE3/K1ABC are one station (aram-407-fw). */
#define JS8_REPLIED_N  16
#define JS8_REPLIED_MS 300000u
struct js8_replied { struct { char call[JS8_CALL_LEN]; uint32_t ms; } b[JS8_REPLIED_N]; };
bool js8_reply_ok(struct js8_replied *r, const char *call, uint32_t ms);
void js8_reply_sent(struct js8_replied *r, const char *call, uint32_t ms);
/* 1 with the heartbeat's frame when one is due and set, else 0 */
int  js8_station_hb_due(struct js8_station *st, int64_t t_ms, struct js8_air *a);
#endif
