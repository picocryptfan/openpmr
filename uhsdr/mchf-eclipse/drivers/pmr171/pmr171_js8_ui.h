/* PMR-171: JS8's own screen, in place of the FT8 view when the mode setting is JS8
 * (523 values 3-6), and the messages written here (js8/js8_compose). The modes glue keeps the key
 * line and the key's message line; this draws the rest. */
#ifndef PMR171_JS8_UI_H
#define PMR171_JS8_UI_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "uimodes.h"
bool Pmr171Js8Ui_On(void);                            /* the mode setting is JS8 */
void Pmr171Js8Ui_Draw(uint8_t sel, uint8_t sort);     /* the whole view but the two key lines */
unsigned Pmr171Js8Ui_Tick(uint8_t sel, uint8_t sort); /* each 100 ms: what changed; the decode count */
void Pmr171Js8Ui_Step(bool on);                       /* ft8-stall-5: each pass, a row of a staged list redraw (keyed), then the side column; on false drops it */
void Pmr171Js8Ui_List(uint8_t sel, uint8_t sort);     /* the knob or a new sort */
void Pmr171Js8Ui_Line(void);                          /* the receive line, 206 to 228 */
uint16_t Pmr171Js8Ui_LineN(void);                     /* times the receive line was drawn: a key's message over it needs drawing again */
unsigned Pmr171Js8Ui_Lines(void);                     /* the decodes listed */
size_t Pmr171Js8Ui_Bar(const um_pair_t **p);          /* the key line's pairs */
/* js8-keypad: a key on the JS8 screen; true: taken, *msg what the key line says (NULL nothing). sel, sort: the row picked */
bool Pmr171Js8Ui_Key(unsigned key, bool is_long, int arg, uint8_t sel, uint8_t sort, const char **msg);
void Pmr171Js8Ui_Closed(void);     /* the mode left JS8: the writing's pages close, the draft kept */
bool Pmr171Js8Ui_BarStays(void);   /* the key line is up while a message is written or sent, key labels or not */
bool Pmr171Js8Ui_BarStale(void);   /* it isn't the one last given out */
#endif
