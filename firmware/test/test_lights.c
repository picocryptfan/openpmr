/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the SET menu's lights and fan (lights.h). */
#include <stdio.h>
#include "lights.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    static const unsigned duty[LIGHTS_LEVELS] = { 16, 12, 8, 4, 2, 1 };

    /* each level's pattern: its on steps over one and two periods */
    for (uint8_t l = 0; l < LIGHTS_LEVELS; l++) {
        unsigned on = 0, on2 = 0;
        for (uint32_t s = 0; s < LIGHTS_STEPS; s++)
            on += lights_on(l, s);
        for (uint32_t s = 0; s < 2 * LIGHTS_STEPS; s++)
            on2 += lights_on(l, s + 1000u * LIGHTS_STEPS);
        CHECK(lights_duty(l) == duty[l], "level %u duty %u", l, lights_duty(l));
        CHECK(on == duty[l] && on2 == 2 * duty[l], "level %u on %u of 16, %u of 32", l, on, on2);
    }
    CHECK(lights_on(0, 7) && lights_on(5, 0) && !lights_on(5, 1) && !lights_on(5, 15), "level 0 or 5 steps");
    CHECK(lights_pattern(9) == lights_pattern(5), "a level past 5 not the dimmest");
    /* no long dark run at the middle levels: on at least once in every 8 steps */
    for (uint8_t l = 0; l <= 4; l++)
        for (uint32_t s = 0; s < LIGHTS_STEPS; s++) {
            unsigned on = 0;
            for (uint32_t k = 0; k < 8; k++)
                on += lights_on(l, s + k);
            CHECK(on > 0, "level %u dark for 8 steps from %u", l, s);
        }

    /* the fan's levels and rows */
    CHECK(lights_fan_level(20) == 0 && lights_fan_level(30) == 0 && lights_fan_level(39) == 0, "level 0");
    CHECK(lights_fan_level(40) == 1 && lights_fan_level(45) == 1 && lights_fan_level(50) == 2, "levels 1-2");
    CHECK(lights_fan_level(69) == 3 && lights_fan_level(70) == 3 && lights_fan_level(120) == 3, "level 3");
    CHECK(lights_fan_row(3) == 0 && lights_fan_row(0) == 3 && lights_fan_row(7) == 0, "rows");

    /* the hysteresis, rising: off to 44, on at 45; falling: on down to 44, off at 43 */
    struct lights_fan f;
    lights_fan_init(&f);
    CHECK(lights_fan_step(&f, 25, 45, 1) == LIGHTS_FAN_OFF, "on at 25");
    CHECK(lights_fan_step(&f, 44, 45, 1) == LIGHTS_FAN_OFF, "on at 44 rising");
    CHECK(lights_fan_step(&f, 45, 45, 1) == 1, "not level 1 at 45");
    CHECK(lights_fan_step(&f, 44, 45, 1) == 1, "off at 44 falling");
    CHECK(lights_fan_step(&f, 43, 45, 1) == LIGHTS_FAN_OFF, "still on at 43");
    CHECK(lights_fan_step(&f, 44, 45, 1) == LIGHTS_FAN_OFF, "on at 44 rising again");
    /* FAN-AUTO off: full whenever on */
    CHECK(lights_fan_step(&f, 45, 45, 0) == LIGHTS_FAN_FULL, "not full with FAN-AUTO off");
    CHECK(lights_fan_step(&f, 75, 45, 1) == LIGHTS_FAN_FULL, "not full at 75");
    /* the lowest threshold: on at 30 (level 0), held at 29 */
    lights_fan_init(&f);
    CHECK(lights_fan_step(&f, 30, 30, 1) == 0, "not level 0 at 30");
    CHECK(lights_fan_step(&f, 29, 30, 1) == 0, "off at 29");
    CHECK(lights_fan_step(&f, 28, 30, 1) == LIGHTS_FAN_OFF, "on at 28");

    /* start-up (fan-quiet): off before the first reading, the rule after it */
    lights_fan_init(&f);
    CHECK(lights_fan_temp(0, 0, 0, 0, 0) == LIGHTS_TEMP_PENDING, "not waiting at power-on");
    CHECK(lights_fan_step(&f, lights_fan_temp(0, 0, 0, 0, 900), 45, 1) == LIGHTS_FAN_OFF, "on before the first reading");
    CHECK(lights_fan_step(&f, lights_fan_temp(1, 50, 0, 0, 1000), 45, 1) == 2, "not the rule's level 2 at 50");
    lights_fan_init(&f);
    CHECK(lights_fan_step(&f, lights_fan_temp(1, 25, 0, 0, 1000), 45, 1) == LIGHTS_FAN_OFF, "on at 25 after start");
    /* a failed sensor: full, auto or not */
    CHECK(lights_fan_step(&f, lights_fan_temp(0, 0, 1, 0, 300), 45, 1) == LIGHTS_FAN_FULL, "not full on a failed sensor");
    CHECK(lights_fan_step(&f, lights_fan_temp(0, 0, 1, 0, 60000), 45, 0) == LIGHTS_FAN_FULL, "not full, failed, auto off");
    /* no reading within the wait: full */
    lights_fan_init(&f);
    CHECK(lights_fan_step(&f, lights_fan_temp(0, 0, 0, 0, LIGHTS_FAN_WAIT_MS - 1), 45, 1) == LIGHTS_FAN_OFF, "on before the wait ends");
    CHECK(lights_fan_step(&f, lights_fan_temp(0, 0, 0, 0, LIGHTS_FAN_WAIT_MS), 45, 1) == LIGHTS_FAN_FULL, "not full when no reading comes");
    /* TX: full before a reading, the rule after it */
    lights_fan_init(&f);
    CHECK(lights_fan_step(&f, lights_fan_temp(0, 0, 0, 1, 0), 45, 1) == LIGHTS_FAN_FULL, "not full in TX before a reading");
    CHECK(lights_fan_step(&f, lights_fan_temp(1, 60, 0, 1, 2000), 45, 1) == 3, "not the rule's level 3 at 60 in TX");

    /* unknown temperature: the fan runs full, from off, auto or not */
    lights_fan_init(&f);
    CHECK(lights_fan_step(&f, LIGHTS_TEMP_UNKNOWN, 70, 1) == LIGHTS_FAN_FULL, "unknown, auto: not full");
    CHECK(lights_fan_step(&f, LIGHTS_TEMP_UNKNOWN, 30, 0) == LIGHTS_FAN_FULL, "unknown: not full");
    CHECK(lights_fan_step(&f, 69, 70, 1) == 3, "on from unknown: not held at 69");

    /* the board table: the PMR-171's pins for every model and variant for now */
    const struct lights_board *b = lights_board(6, 1);
    CHECK(b && b->line[LIGHTS_BACKLIGHT].port == 'D' && b->line[LIGHTS_BACKLIGHT].pin == 2, "backlight not PD2");
    CHECK(b && b->line[LIGHTS_LED].port == 'B' && b->line[LIGHTS_LED].pin == 9, "LED not PB9");
    CHECK(b && b->line[LIGHTS_FAN].port == 'G' && b->line[LIGHTS_FAN].pin == 12, "fan not PG12");
    CHECK(b && b->keyled_pin == 14 && b->keyled_exp == 1, "KEY-LED not row 1 pin 14");
    CHECK(lights_board(0, 3) == b, "another model not the PMR-171's row");

    /* the key light: KEY-LED on by default, off while the screen sleeps, back at wake */
    CHECK(LIGHTS_KEYLED_DEFAULT == 1, "KEY-LED not on by default");
    struct lights_key k;
    lights_key_init(&k);
    CHECK(lights_key_step(&k, 1, 0, 0) == 1, "start-up: not lit");
    lights_key_result(&k, 1, 1, 0);
    CHECK(lights_key_step(&k, 1, 0, 5) == -1, "lit: written again");
    CHECK(lights_key_step(&k, 1, 1, 10) == 0, "sleep: not off");
    lights_key_result(&k, 0, 1, 10);
    CHECK(lights_key_step(&k, 1, 1, 20) == -1, "asleep: written again");
    CHECK(lights_key_step(&k, 1, 0, 30) == 1, "wake: not lit");
    lights_key_result(&k, 1, 1, 30);
    CHECK(lights_key_step(&k, 0, 0, 40) == 0, "KEY-LED off: still lit");
    lights_key_result(&k, 0, 1, 40);
    CHECK(lights_key_step(&k, 0, 0, 50) == -1 && lights_key_step(&k, 0, 1, 60) == -1, "KEY-LED off: written");
    CHECK(lights_key_step(&k, 0, 0, 70) == -1, "KEY-LED off, wake: lit");
    lights_key_init(&k);
    CHECK(lights_key_step(&k, 0, 0, 0) == 0, "start-up, KEY-LED stored off: the table's high level left");
    /* a failed write waits a second, and gives up after LIGHTS_KEY_TRIES */
    lights_key_init(&k);
    uint32_t now = 1000;
    for (unsigned i = 0; i < LIGHTS_KEY_TRIES; i++) {
        CHECK(lights_key_step(&k, 1, 0, now) == 1, "try %u not made", i);
        lights_key_result(&k, 1, 0, now);
        CHECK(lights_key_step(&k, 1, 0, now + LIGHTS_KEY_RETRY_MS - 1) == -1, "try %u: no wait", i);
        now += LIGHTS_KEY_RETRY_MS;
    }
    CHECK(lights_key_step(&k, 1, 0, now + 5000) == -1, "past the tries: written again");
    CHECK(lights_key_step(&k, 1, 1, now + 5001) == 0, "a new level after the tries: not tried");
    lights_key_result(&k, 0, 1, now + 5001);
    CHECK(lights_key_step(&k, 1, 0, now + 5002) == 1, "wake after a give-up: not tried");

    printf("lights: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
