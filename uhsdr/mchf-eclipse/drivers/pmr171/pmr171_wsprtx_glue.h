/* PMR-171: sending WSPR beacons from the radio (firmware/wspr/wspr_tx.c), in pmr171_wspr_glue.c. The FT8 glue ticks it and its TX audio
 * hook takes its samples; the WSPR page sets it. Off at each power-up: nothing here is saved. */
#ifndef PMR171_WSPRTX_GLUE_H
#define PMR171_WSPRTX_GLUE_H
#include <stdint.h>

struct pmr171_wsprtx_view {
    char     call[12], grid[5];
    uint8_t  every, next;        /* one slot in every, 0 off; one beacon asked for */
    uint8_t  run;                /* enum wsprt_run */
    uint8_t  by_link;            /* on, and an app started it */
    uint8_t  hours;              /* the schedule ends this long after its start */
    int8_t   dbm;                /* the message's, -1 not known */
    char     by[20];             /* where it comes from: "1W", "by the meter" */
    uint16_t row_dw, dw;         /* the Power row, 0.1 W; what a beacon gives here: 0 not known */
    uint16_t last_dw, last_swr;  /* the last beacon by the radio's meter, 0.1 W and SWR x 100: 0 not read */
    uint16_t tone;               /* the user's, 0 a free one */
    uint16_t air_hz;             /* this beacon's or the last one's, 0 none yet */
    uint16_t sent;
    int32_t  until_s, left_s;    /* to the next beacon's audio, -1 none; of the one on the air */
    int32_t  end_s;              /* to the schedule's end, -1 none on */
    uint8_t  stop;               /* enum wsprt_stop: why the last one ended */
    const char *no;              /* why it can't send now, NULL when it can */
    const char *ended;           /* why it went off, "" while on or never on */
};
#ifdef PMR171_RX_ONLY
#define Pmr171WsprTx_Keyed()   ((_Bool)0)
#define Pmr171WsprTx_Sending() ((_Bool)0)
#define Pmr171WsprTx_Stop()    ((void)0)
#define Pmr171WsprTx_LinkGone(port) ((void)0)
#else
_Bool Pmr171WsprTx_Keyed(void);                  /* from the key-up asked for until its unkey */
_Bool Pmr171WsprTx_Unkeys(void);                 /* stopped in that time: the next tick unkeys */
_Bool Pmr171WsprTx_Sending(void);                /* on: a beacon under way, or slots to come. A PTT press in the wait
                                                  * is no stop but the operator's own key-up: Pmr171Ft8_Sending asks Keyed */
uint8_t  Pmr171WsprTx_Audio(void);               /* the audio interrupt: 0 none, 1 silence, 2 its samples */
uint32_t Pmr171WsprTx_Fill(float *out, uint32_t n);
void Pmr171WsprTx_Tick(uint32_t now, int64_t off);   /* each main-loop pass, off to UTC */
const char *Pmr171WsprTx_Every(uint8_t every);   /* 0 (off), 2, 3, 5 or 10: NULL, or why not */
const char *Pmr171WsprTx_Next(void);             /* one beacon in the next slot: NULL, or why not */
void Pmr171WsprTx_ToneStep(int d);               /* a free one, then 1410 to 1590 Hz by 5 */
void Pmr171WsprTx_PowerStep(int d);              /* 0.2, 0.5, 1, 2 or 5 W: the beacon's own power */
void Pmr171WsprTx_HoursStep(int d);              /* 1, 2, 4, 8 or 24 h */
void Pmr171WsprTx_Page(void);                    /* the WSPR page is up (each of its ticks): a schedule started there ends when it is left */
void Pmr171WsprTx_Stop(void);                    /* a program's stop, from an interrupt too: the beacon and its schedule end in the next pass */
/* The link: the rows, every one or none (dw 0.1 W, tone 0 or 1410 to 1590 Hz); a start for port, whose leaving ends it (next: one beacon). NULL, or why not */
const char *Pmr171WsprTx_Rows(uint16_t dw, uint8_t hours, uint16_t tone);
const char *Pmr171WsprTx_LinkStart(int port, uint8_t every, _Bool next);
void Pmr171WsprTx_LinkGone(int port);            /* port's session ended or gave control back: what it started ends, though a new one is in control by the next tick */
void Pmr171WsprTx_View(struct pmr171_wsprtx_view *v);
/* a key's event: 1 when it only stopped a beacon. on_screen: the WSPR page is up with nothing over it */
int  Pmr171WsprTx_PanelKey(unsigned key, int is_long, int on_screen);
_Bool Pmr171WsprTx_Ended(const char **why);      /* it went off, or a "next" was sent (*why NULL): once */
#endif
#endif
