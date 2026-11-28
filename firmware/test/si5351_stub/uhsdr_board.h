/* Host stand-in for UHSDR's board header: just what osc_si5351a.c needs to build
 * for the PMR-171 on a PC (test/test_si5351.c). */
#ifndef UHSDR_BOARD_H
#define UHSDR_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "uhsdr_types.h"
#define USE_OSC_SI5351A
#define PMR171_BOARD
#define UI_BRD_OVI40 /* the PMR-171 build is an OVI40 H7 one: quadrature must stay off */
#define UNUSED(x) ((void)(x))
enum { HAL_OK = 0, HAL_ERROR = 1 };
struct test_ts { int debug_si5351a_pllreset; };
extern struct test_ts ts;
#endif
