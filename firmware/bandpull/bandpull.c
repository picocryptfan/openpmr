/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "bandpull.h"

uint32_t bandpull_apply(uint32_t hz, uint32_t start, uint32_t size, int on)
{
    if (!on || size == 0u)
        return hz;
    if (hz >= start && hz - start <= size)
        return hz;
    return start + (size < BANDPULL_OFFSET_HZ ? size : BANDPULL_OFFSET_HZ);
}
