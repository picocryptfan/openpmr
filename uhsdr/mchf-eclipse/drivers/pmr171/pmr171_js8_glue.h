/* PMR-171: JS8 receive (firmware/js8) on the FT8 glue's audio tap, mode arena and
 * clock, decoded in slices from the main loop, and the JS8 send (firmware/js8/js8_run)
 * on the FT8 glue's TX audio and PTT hold: each key-up through the TX check. */
#ifndef PMR171_JS8_GLUE_H
#define PMR171_JS8_GLUE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct arena;
struct js8_rx;
struct js8_station;
/* read by SWD (tools/swd/run.py diag): the open submode's slots since it was opened, kept after it closes; every slot
 * that gave no list is in lost, whatever the cause (js8.h's js8_stats) */
#define PMR171_JS8DIAG_MAGIC 0x4A533831u   /* "JS81" */
typedef struct { uint32_t magic, sub, slots, decoded, lost, late, dropped, cut, shorted, missed, hurried, slice_max;
    /* all speeds at once: 1 while it does; then by speed, Normal, Fast, Turbo, Slow: the slots of the ones not chosen that
     * gave a list, those of them that were cut short, and those lost; of each speed the longest slice and the longest whole
     * decode, its slices added up, in cycles */
    uint32_t all, other_slots[4], other_cut[4], other_lost[4], sub_slice[4], sub_dec[4]; } pmr171_js8diag_t;
extern volatile pmr171_js8diag_t pmr171_js8diag;
extern uint8_t pmr171_js8_all;   /* EEPROM_PMR171_JS8_ALL: 1, the other speeds are heard beside the one chosen */
#define JS8_MODE_FIRST 3u   /* pmr171_ft8_mode 3-6: JS8 Normal, Fast, Turbo, Slow */
/* js8-keypad: the INFO answer's text, a settings row (ids 997-1011): "" none set. SetInfo: 1 when it is over 30 characters
 * or has one JS8 can't send, and nothing changes */
void Pmr171Js8_InfoText(char *buf, size_t n);
int  Pmr171Js8_SetInfo(const char *t);
bool Pmr171Js8_Open(struct arena *a, uint8_t mode, uint32_t rate);   /* rate: the tap's, a whole multiple of 12 kHz */
void Pmr171Js8_Close(void);
bool Pmr171Js8_IsOpen(void);
void Pmr171Js8_Feed(const float *x, uint32_t n, int64_t t_ms);       /* the tap's samples, the first at local t_ms */
void Pmr171Js8_Run(uint32_t now, int64_t off, bool tx);              /* each main-loop pass: one decode slice at most */
const struct js8_rx *Pmr171Js8_Decodes(int *n, uint32_t *gen);      /* the last slot's frames, the chosen speed's first, then each other speed's last slot's (NULL, 0 none) */
const struct js8_station *Pmr171Js8_Station(uint32_t *msgs);        /* activity, heartbeats, inbox; msgs joined */
int Pmr171Js8_Line(int i, char *out, size_t n);                    /* frame i of the list as text, 0; -1 none */
const char *Pmr171Js8_From(int i, int8_t *snr);                     /* who sent frame i, from the frames joined before it, and the message's dB; NULL not known */
uint32_t Pmr171Js8_SliceMax(void);                                   /* the longest slice, DWT cycles */
/* JS8_CTL: mode 0 turns JS8 off (FT8 and FT4 stay as they are), 1-4 Normal, Fast, Turbo, Slow (setting 523 3-6);
 * offset_ms moves JS8's slot clock, held until the radio restarts */
void Pmr171Js8_SetCtl(uint8_t mode, int16_t offset_ms);
void Pmr171Js8_Ctl(uint8_t *mode, int16_t *offset_ms);
/* JS8_TABLE rows of table (0 activity, 1 heartbeats, 2 inbox) from row *at into rows: OPROTO_FT8_LAST when the last is in */
uint8_t Pmr171Js8_TablePart(uint8_t table, int *at, uint8_t *rows, size_t cap, uint8_t *n, uint16_t *len);
/* the screen's TX mark: true while a message sends (run enum js8r_run, frame n of m from 1, the text on the air,
 * auto an automatic reply); false when idle and always on a receive-only image */
bool Pmr171Js8_TxView(uint8_t *run, uint8_t *frame, uint8_t *frames, const char **text, bool *autoreply);
/* trip-beacons: why a trip or a refusal turned the automatic replies off (the refusal's text), until the
 * link turns them on again; NULL otherwise and on a receive-only image */
const char *Pmr171Js8_AutoStop(void);
#ifndef PMR171_RX_ONLY
struct oproto_msg;
int  Pmr171Js8_Send(int port, uint8_t action, uint16_t value, const uint8_t *t, uint16_t n);   /* JS8_SEND: 0 or a code */
void Pmr171Js8_LinkGone(int port);      /* TX image: port's session or control ended: the message it started ends */
int  Pmr171Js8_TxMsg(struct oproto_msg *m);                          /* JS8_TX now */
/* js8-keypad: a message written on the radio goes through Pmr171Js8_Send as a link's does, with no link to lose but the one whose KEY sent it; how
 * js8_run.h's (JS8R_TEXT, HB, CQ), text UTF-8, hz its audio offset. NULL when it waits for its slot, else why nothing sends */
const char *Pmr171Js8_PanelSend(uint8_t how, const char *text, uint16_t hz);
/* a panel key while a JS8 message is under way: true when the key was the stop and does nothing else. MENU stops any
 * message; every other key but the ones that pick a row stops the radio's own (on_screen: the JS8 screen takes the keys).
 * int, not bool: pmr171_uikeys_glue.c calls it with UHSDR's bool */
int Pmr171Js8_PanelKey(unsigned key, int is_long, int on_screen);
/* true once when the radio's own message ended: *why NULL when it went out whole, else what stopped it */
bool Pmr171Js8_PanelEnd(const char **why);
void Pmr171Js8_Me(char call[12], char grid[5]);                      /* who it goes out as: the station, the GPS grid over it */
void Pmr171Js8_SendTick(uint32_t now, int64_t off);                  /* each main-loop pass, JS8 open or not */
bool Pmr171Js8_Keyed(void);                                          /* a frame keyed: the PTT handler holds TX on */
bool Pmr171Js8_Unkeys(void);                                         /* stopped while keyed: the next tick unkeys */
uint8_t  Pmr171Js8_TxAudio(void);                                    /* the audio interrupt: 0 not sending, 1 silence, 2 samples */
uint32_t Pmr171Js8_TxFill(float *out, uint32_t n);                   /* the frame's samples; fewer than n at its end */
#endif
#endif
