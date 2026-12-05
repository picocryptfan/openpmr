/* SPDX-License-Identifier: GPL-3.0-or-later
 * lights: the stock's SET-menu lights and fan (docs/reports/settings-trace.md).
 * Three lines dimmed in software from one 6-level table of 16-step on/off
 * patterns (the backlight, the green LED, the fan), and the fan rule: on at or
 * above FAN-EN-TEMP, off below it less 1 degC, run when the temperature is
 * unknown.  Pure: fed the level, the step and the temperature, no hardware.
 * The lines' pins come from a table keyed by model id and board variant. */
#ifndef LIGHTS_H
#define LIGHTS_H
#include <stdint.h>   /* no stdbool: UHSDR's menu code has its own bool */

#define LIGHTS_LEVELS 6u        /* 0 brightest (16 of 16 on) ... 5 dimmest (1 of 16) */
#define LIGHTS_STEPS  16u       /* steps in one pattern */

/* The settings, as the stock's SET menu has them (range, default) */
#define LIGHTS_KEYLED_DEFAULT     1u   /* KEY-LED 0-1: on (the stock's is off) */
#define LIGHTS_LEVEL_MAX          5u   /* BACKLIGHT and LED_BRIGHTNESS 0-5, stored reversed (0 brightest) */
#define LIGHTS_LEVEL_DEFAULT      0u
#define LIGHTS_FAN_TEMP_MIN       30u  /* FAN-EN-TEMP 30-70 degC, step 1 */
#define LIGHTS_FAN_TEMP_MAX       70u
#define LIGHTS_FAN_TEMP_DEFAULT   45u
#define LIGHTS_FAN_AUTO_DEFAULT   1u   /* FAN-AUTO 0-1: on, the level follows the temperature */
#define LIGHTS_SLEEP_MAX          15u  /* AUTO-SLEEP 0 off, 1-15 x 10 s; 8 the menu's default */
#define LIGHTS_SLEEP_MENU_DEFAULT 8u
#define LIGHTS_SLEEP_STEP_S       10u
#define LIGHTS_BEEP_MAX           20u  /* KEY-VOLUME 0-20, 10 by default; the beep is on iff > 0 */
#define LIGHTS_BEEP_DEFAULT       10u

#define LIGHTS_TEMP_UNKNOWN INT16_MIN  /* no reading: the fan runs */
#define LIGHTS_TEMP_PENDING (INT16_MIN + 1) /* no reading yet at start-up: the fan waits, off */
#define LIGHTS_FAN_WAIT_MS  10000u     /* the longest the fan waits for the first reading */
#define LIGHTS_FAN_OFF      0xFFu      /* lights_fan_step: the fan is off */
#define LIGHTS_FAN_FULL     3u         /* the fan's top level (pattern row 0) */

enum lights_line { LIGHTS_BACKLIGHT = 0, LIGHTS_LED, LIGHTS_FAN, LIGHTS_LINES };

/* The level's 16-step pattern, bit k for step k; a level past 5 is 5. */
uint16_t lights_pattern(uint8_t level);
/* The steps of 16 the level is on: 16, 12, 8, 4, 2, 1. */
unsigned lights_duty(uint8_t level);
/* Whether a line at this level is on at this step (step taken mod 16). */
int lights_on(uint8_t level, uint32_t step);

/* The fan's level 0-3 for a temperature with FAN-AUTO on: (t - 30) / 10, 0 below
 * 30, 3 above 69. */
uint8_t lights_fan_level(int16_t temp_c);
/* The pattern row for a fan level: 3 - level (level 3 runs full). */
uint8_t lights_fan_row(uint8_t level);

struct lights_fan { uint8_t on; };
void lights_fan_init(struct lights_fan *f);
/* One fan update: on at or above en_temp, or when temp_c is LIGHTS_TEMP_UNKNOWN;
 * off below en_temp - 1, or when temp_c is LIGHTS_TEMP_PENDING; between the two it
 * stays as it was.  Returns the fan's
 * level (FAN-AUTO on: lights_fan_level, off or unknown: full), or LIGHTS_FAN_OFF. */
uint8_t lights_fan_step(struct lights_fan *f, int16_t temp_c, uint8_t en_temp, int fan_auto);
/* The rule's input (fan-quiet): the reading when there is one (have); else
 * LIGHTS_TEMP_UNKNOWN (full) on a failed sensor, in TX, or once waited_ms since the
 * first pass reaches LIGHTS_FAN_WAIT_MS; else LIGHTS_TEMP_PENDING (off). */
int16_t lights_fan_temp(int have, int16_t temp_c, int failed, int tx, uint32_t waited_ms);

/* The key light (docs/reports/key-light.md): one expander pin, on or off, lit while
 * KEY-LED is on and the screen is awake, as the stock's sleep turns it off and its
 * wake back on. lights_key_step gives the level to write now, or -1 when there is
 * nothing to write: the pin already holds it, a failed write waits
 * LIGHTS_KEY_RETRY_MS, or LIGHTS_KEY_TRIES writes of this level failed. The caller
 * reports each write with lights_key_result. */
#define LIGHTS_KEY_UNKNOWN  0xFFu
#define LIGHTS_KEY_RETRY_MS 1000u
#define LIGHTS_KEY_TRIES    5u
struct lights_key { uint8_t level, want, fails; uint32_t fail_ms; };
void lights_key_init(struct lights_key *k);
int lights_key_step(struct lights_key *k, uint8_t key_led, int blanked, uint32_t now_ms);
void lights_key_result(struct lights_key *k, int level, int ok, uint32_t now_ms);

/* A line's pin: a GPIO ('A'-'K', pin 0-15), or an expander pin. */
#define LIGHTS_ANY      0xFFu  /* any model id or variant */
#define LIGHTS_EXP_NONE 0xFFu  /* not on an expander, or which one is not known */
struct lights_pin { char port; uint8_t pin; };
struct lights_board {
    uint8_t model, variant;            /* model identity 0-7 and board variant 1-3, or LIGHTS_ANY */
    struct lights_pin line[LIGHTS_LINES];
    uint8_t keyled_exp, keyled_pin;    /* KEY-LED: expander index 0-7 and its pin */
};
/* The row for a model and variant; NULL when no row has them. */
const struct lights_board *lights_board(uint8_t model, uint8_t variant);
#endif
