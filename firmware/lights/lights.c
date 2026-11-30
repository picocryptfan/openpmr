/* SPDX-License-Identifier: GPL-3.0-or-later
 * lights: the SET menu's lights and fan (lights.h). */
#include <stddef.h>
#include "lights.h"

/* The stock's 6-level table as duty steps (16, 12, 8, 4, 2 and 1 of 16 on), the
 * on steps spread through the 16 so the dim levels flicker least. */
static const uint16_t pattern[LIGHTS_LEVELS] = { 0xFFFFu, 0x3F3Fu, 0x0F0Fu, 0x0303u, 0x0101u, 0x0001u };

uint16_t lights_pattern(uint8_t level)
{
    return pattern[level < LIGHTS_LEVELS ? level : LIGHTS_LEVELS - 1u];
}

unsigned lights_duty(uint8_t level)
{
    unsigned n = 0;
    for (uint16_t p = lights_pattern(level); p; p &= (uint16_t)(p - 1u))
        n++;
    return n;
}

bool lights_on(uint8_t level, uint32_t step)
{
    return (lights_pattern(level) >> (step % LIGHTS_STEPS)) & 1u;
}

uint8_t lights_fan_level(int16_t temp_c)
{
    if (temp_c < 30)
        return 0;
    if (temp_c > 69)
        return LIGHTS_FAN_FULL;
    return (uint8_t)((temp_c - 30) / 10);
}

uint8_t lights_fan_row(uint8_t level)
{
    return (uint8_t)(LIGHTS_FAN_FULL - (level > LIGHTS_FAN_FULL ? LIGHTS_FAN_FULL : level));
}

void lights_fan_init(struct lights_fan *f)
{
    f->on = false;
}

uint8_t lights_fan_step(struct lights_fan *f, int16_t temp_c, uint8_t en_temp, bool fan_auto)
{
    if (temp_c == LIGHTS_TEMP_UNKNOWN) {
        f->on = true;
        return LIGHTS_FAN_FULL;
    }
    if (temp_c >= (int16_t)en_temp)
        f->on = true;
    else if (temp_c < (int16_t)en_temp - 1)
        f->on = false;
    if (!f->on)
        return LIGHTS_FAN_OFF;
    return fan_auto ? lights_fan_level(temp_c) : LIGHTS_FAN_FULL;
}

/* TBR-119 and Q900 rows are not known yet: they go before the PMR-171's, which
 * takes every model and variant for now.  KEY-LED is expander pin 14; which
 * expander is not traced (docs/reports/settings-trace.md), so none. */
static const struct lights_board boards[] = {
    { LIGHTS_ANY, LIGHTS_ANY,
      { [LIGHTS_BACKLIGHT] = { 'D', 2 }, [LIGHTS_LED] = { 'B', 9 }, [LIGHTS_FAN] = { 'G', 12 } },
      LIGHTS_EXP_NONE, 14 },
};

const struct lights_board *lights_board(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof boards / sizeof boards[0]; i++) {
        const struct lights_board *b = &boards[i];
        if ((b->model == LIGHTS_ANY || b->model == model) && (b->variant == LIGHTS_ANY || b->variant == variant))
            return b;
    }
    return NULL;
}
