/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the red line of a trip or a refusal, on a page and on the main screen
 * (chan-draw-2, -3). A protection's trip and a refused key-up are seen at once, whatever is open:
 * in the open page's line, or over the main screen's spectrum. This says which text shows and how
 * long, one rule for both; the glue (pmr171_uikeys_glue.c, ui_driver.c) draws it.
 *  - A trip or a refusal stays until a key pressed after it was up UK_ALERT_SEEN_MS, or the next
 *    key-up. The press that was refused, or that came as it tripped, doesn't take it away.
 *  - A warning given while keyed (the watt protection's V/UHF pass) goes with the key-up's end.
 *  - With neither, a page says "TX is on" while keyed, unless it shows its own TX mark (the main
 *    screen has its own).
 *  - A page opened or closed under a trip changes only where the text is, not how long.
 * _Bool, not stdbool.h: the fork has a bool of its own.
 * Header only, no hardware: built into the firmware and the host tests. */
#ifndef UK_ALERTLINE_H
#define UK_ALERTLINE_H
#include <stdint.h>
#include <string.h>

#define UK_ALERT_SEEN_MS 300u
#define UK_ALERT_MAX 47u          /* the longest text */
#define UK_ALERT_TX "TX is on"

typedef struct {
    char text[UK_ALERT_MAX + 1];
    uint32_t at;                  /* when it came */
    _Bool on, warn, tx;            /* text is up; it is the keyed warning; keyed as last told */
    _Bool main, drawn;            /* the main screen's spectrum gives its place to the text; the text there is whole */
} uk_alert_t;

/* true: a new text; false: the same one again, or a warning under a trip's or a refusal's text */
static inline _Bool uk_alert_note(uk_alert_t *a, const char *txt, _Bool warn, uint32_t now)
{
    if (a->on && warn && !a->warn)
        return 0;
    if (a->on && a->warn == warn && strncmp(a->text, txt, UK_ALERT_MAX) == 0)
        return 0;
    strncpy(a->text, txt, UK_ALERT_MAX);
    a->text[UK_ALERT_MAX] = 0;
    a->at = now;
    a->on = 1;
    a->warn = warn;
    a->drawn = 0;
    return 1;
}

/* a key went down */
static inline void uk_alert_key(uk_alert_t *a, uint32_t now)
{
    if (a->on && !a->warn && (uint32_t)(now - a->at) >= UK_ALERT_SEEN_MS)
        a->on = 0;
}

/* each pass: keyed or not */
static inline void uk_alert_tx(uk_alert_t *a, _Bool tx)
{
    if (tx && !a->tx && !a->warn)
        a->on = 0;            /* the next key-up */
    if (!tx && a->warn)
        a->on = a->warn = 0;
    a->tx = tx;
}

/* the text to show, NULL for none. own_tx: the page shows its own TX mark */
static inline const char *uk_alert_text(const uk_alert_t *a, _Bool own_tx)
{
    return a->on ? a->text : a->tx && !own_tx ? UK_ALERT_TX : NULL;
}

/* the main screen, each pass. visible: no page is over it. DRAW: draw the text now; GONE: the spectrum back */
enum { UK_AM_NONE, UK_AM_DRAW, UK_AM_GONE };
static inline int uk_alert_main(uk_alert_t *a, _Bool visible)
{
    if (a->on && visible) {
        const int r = a->drawn ? UK_AM_NONE : UK_AM_DRAW;
        a->main = a->drawn = 1;
        return r;
    }
    if (!a->main)
        return UK_AM_NONE;
    a->main = a->drawn = 0;
    return UK_AM_GONE;
}

/* the spectrum was started again (a mode, a layout, a picture's end): the text is drawn again over it */
static inline void uk_alert_wiped(uk_alert_t *a) { a->drawn = 0; }
#endif
