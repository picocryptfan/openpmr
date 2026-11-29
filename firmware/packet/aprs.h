/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: APRS over AX.25 UI frames. Position reports built and
 * parsed, uncompressed (DDMM.hh, 1/100 minute) and compressed (base 91, about
 * 0.3 m), each with its symbol (table and code); messages with their number,
 * and the ack and rej; a station list in a fixed table (call, position, symbol,
 * last heard, path), the oldest dropped when full; the beacon interval as a
 * setting. Positions are signed micro-degrees, north and east positive.
 * Integer only. Portable C11, no allocation, no hardware.
 */
#ifndef PK_APRS_H
#define PK_APRS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ax25.h"

#define APRS_TOCALL         "APZ171"    /* the experimental block, until one is registered */
#define APRS_COMMENT_MAX    63u
#define APRS_ADDR_MAX       9u
#define APRS_TEXT_MAX       67u
#define APRS_ID_MAX         5u
#define APRS_CALL_MAX       9u          /* "N0CALL-15" */
#define APRS_PATH_MAX       96u
#define APRS_STATIONS       32u

struct aprs_pos {
    int32_t lat, lon;                   /* micro-degrees */
    char table, code;                   /* symbol: '/' or '\\' or an overlay, and its code */
    bool messaging;                     /* '=' rather than '!' */
    bool compressed;
    char comment[APRS_COMMENT_MAX + 1];
};

enum aprs_msg_kind { APRS_MSG_TEXT, APRS_MSG_ACK, APRS_MSG_REJ };

struct aprs_msg {
    enum aprs_msg_kind kind;
    char to[APRS_ADDR_MAX + 1];
    char text[APRS_TEXT_MAX + 1];
    char id[APRS_ID_MAX + 1];           /* empty: no ack wanted */
};

struct aprs_station {
    char call[APRS_CALL_MAX + 1];
    int32_t lat, lon;
    char table, code;
    bool used, has_pos;
    uint32_t heard;                     /* seconds, the caller's clock */
    char path[APRS_PATH_MAX];
};

struct aprs_list { struct aprs_station st[APRS_STATIONS]; };

struct aprs_beacon { uint32_t interval_s, next_s; };

enum aprs_kind { APRS_NONE, APRS_POSITION, APRS_MESSAGE, APRS_OTHER };

size_t aprs_pos_build(const struct aprs_pos *p, char *out, size_t max);       /* NUL added */
bool   aprs_pos_parse(const uint8_t *info, size_t n, struct aprs_pos *p);
size_t aprs_msg_build(const struct aprs_msg *m, char *out, size_t max);       /* NUL added */
bool   aprs_msg_parse(const uint8_t *info, size_t n, struct aprs_msg *m);
void   aprs_msg_next_id(uint32_t *counter, char id[APRS_ID_MAX + 1]);        /* 1..99999 */

void   aprs_list_init(struct aprs_list *l);
struct aprs_station *aprs_list_heard(struct aprs_list *l, const char *call, const struct aprs_pos *p,
                                     const char *path, uint32_t now);
const struct aprs_station *aprs_list_find(const struct aprs_list *l, const char *call);
size_t aprs_list_count(const struct aprs_list *l);

/* an APRS UI frame from mycall to APRS_TOCALL over path; the AX.25 bytes */
size_t aprs_frame(const char *mycall, const char *path, const char *info, uint8_t *out, size_t max);
/* a frame heard: the list updated, the position or message filled in */
enum aprs_kind aprs_rx(struct aprs_list *l, const struct ax25_frame *f, uint32_t now,
                       struct aprs_pos *pos, struct aprs_msg *msg);

void   aprs_beacon_set(struct aprs_beacon *b, uint32_t interval_s, uint32_t now);   /* 0: off */
bool   aprs_beacon_due(struct aprs_beacon *b, uint32_t now);

#endif
