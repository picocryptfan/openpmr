/* SPDX-License-Identifier: GPL-3.0-or-later */
/* rx-lines: the receive chip's select, clock and data at rest from our firmware's first step at every start, and in every path that
 * ends in a stop, a wait or the update writer. The glue runs here over a model of its two ports; the paths' order is
 * read from their text, as their register code isn't built here. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "uhsdr_board.h"
#include "pmr171_full_pins.h"
#include "rxlines.h"
#include GLUE

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("  FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

GPIO_TypeDef stub_port[9];
static unsigned clocks, touched, sel_low, early, order_bad;
static uint32_t pull[9][16];
static uint64_t sel_ns;                  /* when the select's level was last written */
static uint8_t board = 0xFFu;            /* what the start words keep; 0xFF: nothing, so the build's own */

static unsigned mode(unsigned p, unsigned n) { return stub_port[p].MODER >> (2u * n) & 3u; }
static unsigned level(unsigned p, unsigned n) { return stub_port[p].ODR >> n & 1u; }
/* after each step: a driven select is high, and nothing else drives before it does */
static void look(void)
{
    if (mode(1, 10) == 1u && !level(1, 10)) sel_low++;
    if ((mode(4, 2) == 1u || mode(4, 6) == 1u) && mode(1, 10) != 1u) order_bad++;
}
static uint64_t now_ns(void)
{
    struct timespec t;
    (void)timespec_get(&t, TIME_UTC);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
uint8_t Pmr171Fault_Board(uint8_t none) { return board == 0xFFu ? none : board; }
void stub_clock(unsigned port) { clocks |= 1u << port; touched++; }
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint32_t pins, GPIO_PinState s)
{
    const unsigned n = (unsigned)(p - stub_port);
    if (!(clocks & 1u << n)) early++;
    if (n == 1u && pins == GPIO_PIN_10) sel_ns = now_ns();
    p->ODR = s ? p->ODR | pins : p->ODR & ~pins;
    touched++;
    look();
}
void HAL_GPIO_Init(GPIO_TypeDef *p, const GPIO_InitTypeDef *g)
{
    const unsigned n = (unsigned)(p - stub_port);
    if (!(clocks & 1u << n)) early++;
    for (unsigned i = 0; i < 16u; i++)
        if (g->Pin & 1u << i) {
            p->MODER = (p->MODER & ~(3u << (2u * i))) | g->Mode << (2u * i);
            pull[n][i] = g->Pull;
        }
    touched++;
    look();
}

static void reset(uint32_t moder, uint32_t odr)
{
    for (unsigned i = 0; i < 9u; i++) stub_port[i] = (GPIO_TypeDef){ moder, odr };
    memset(pull, 0, sizeof pull);
    clocks = touched = sel_low = early = order_bad = 0;
}

static void t_table(void)
{
    const rxl_row_t *r = rxl_row(RXL_PMR171, RXL_ANY_VARIANT);
    CHECK(r != NULL);
    if (r == NULL) return;
    /* the table and the image's constants name the same pins */
    CHECK(&stub_port[r->line[RXL_SEL].port] == PMR171_FULL_PLL_CS_PORT && 1u << r->line[RXL_SEL].pin == PMR171_FULL_PLL_CS_PIN);
    CHECK(&stub_port[r->line[RXL_SCK].port] == PMR171_FULL_PLL_SCK_PORT && 1u << r->line[RXL_SCK].pin == PMR171_FULL_PLL_SCK_PIN);
    CHECK(&stub_port[r->line[RXL_MOSI].port] == PMR171_FULL_PLL_MOSI_PORT && 1u << r->line[RXL_MOSI].pin == PMR171_FULL_PLL_MOSI_PIN);
    CHECK(r->line[RXL_SEL].high == 1u && r->line[RXL_SCK].high == 0 && r->line[RXL_MOSI].high == 0);
    for (unsigned v = 0; v < 4u; v++) CHECK(rxl_row(RXL_PMR171, (uint8_t)v) == r);
    for (unsigned m = 0; m < 256u; m++)
        if (m != RXL_PMR171) CHECK(rxl_row((uint8_t)m, RXL_ANY_VARIANT) == NULL);
}

static void held(void)
{
    CHECK(mode(1, 10) == 1u && level(1, 10) == 1u && pull[1][10] == GPIO_PULLUP);
    CHECK(mode(4, 2) == 1u && level(4, 2) == 0 && pull[4][2] == GPIO_PULLDOWN);
    CHECK(mode(4, 6) == 1u && level(4, 6) == 0 && pull[4][6] == GPIO_PULLDOWN);
    CHECK(sel_low == 0 && early == 0 && order_bad == 0);
}

static void t_hold(void)
{
    board = 0xFFu;
    reset(0xFFFFFFFFu, 0);                   /* as a reset leaves the ports: analog, output registers 0 */
    Pmr171RxLines_Hold();
    held();
    CHECK(stub_port[1].MODER == (0xFFFFFFFFu & ~(2u << 20)) && stub_port[1].ODR == 1u << 10);    /* no other pin */
    CHECK(stub_port[4].MODER == (0xFFFFFFFFu & ~(2u << 4 | 2u << 12)) && stub_port[4].ODR == 0);
    Pmr171RxLines_Hold();                    /* again: nothing moves */
    held();
    reset(0xFFFFFFFFu, 0xFFFFu);             /* output registers high: the clock and data go low before they drive */
    Pmr171RxLines_Hold();
    held();
    /* between two words: the select driven high, the clock and data on SPI4 */
    reset(0xFFFFFFFFu, 1u << 10);
    stub_port[1].MODER = 1u << 20;
    stub_port[4].MODER = 2u << 4 | 2u << 12;
    Pmr171RxLines_Hold();
    held();
    /* in the middle of a word: the select driven low, then high and left there */
    reset(0xFFFFFFFFu, 0);
    stub_port[1].MODER = 1u << 20;
    stub_port[4].MODER = 2u << 4 | 2u << 12;
    Pmr171RxLines_Hold();
    held();
    /* the board as the last start kept it; one the table doesn't know: not a register touched */
    board = RXL_PMR171;
    reset(0xFFFFFFFFu, 0);
    Pmr171RxLines_Hold();
    held();
    for (unsigned m = 0; m < 255u; m++) {
        if (m == RXL_PMR171) continue;
        board = (uint8_t)m;
        reset(0xFFFFFFFFu, 0);
        Pmr171RxLines_Hold();
        CHECK(touched == 0 && stub_port[1].MODER == 0xFFFFFFFFu && stub_port[4].MODER == 0xFFFFFFFFu);
    }
}

/* the shortest time from the call to the select's rise, of many: the ports as given, the clock and data on SPI4 */
static uint64_t rise_ns(uint32_t sel_moder, uint32_t odr)
{
    uint64_t best = UINT64_MAX;
    for (unsigned i = 0; i < 1000u; i++) {
        reset(0xFFFFFFFFu, odr);
        stub_port[1].MODER = sel_moder;
        stub_port[4].MODER = 2u << 4 | 2u << 12;
        const uint64_t t0 = now_ns();
        Pmr171RxLines_Hold();
        if (sel_ns >= t0 && sel_ns - t0 < best) best = sel_ns - t0;
    }
    return best;
}
/* a word under way (the select driven low) gets its time before the select rises, and only then (review-400 L4). Here
 * the wait's turns take 1.6 us or more, at one clock a turn and 6 GHz; without it the rise comes in well under 1 us */
static void t_wait(void)
{
    board = 0xFFu;
    CHECK(WORD_TURNS >= 20u * 480u);         /* 20 us at 480 MHz, were a turn one clock */
    const uint64_t word = rise_ns(1u << 20, 0), high = rise_ns(1u << 20, 1u << 10), floats = rise_ns(0xFFFFFFFFu, 0);
    CHECK(word != UINT64_MAX && word >= 1000u);
    CHECK(high < word / 2u && floats < word / 2u);
}

static char text[1 << 20];
static const char *load(const char *path)
{
    FILE *f = fopen(path, "r");
    text[0] = 0;
    CHECK(f != NULL);
    if (f == NULL) return text;
    const size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    CHECK(n < sizeof text - 1);
    text[n] = 0;
    return text;
}
/* each of the words in s, one after the other, from start on */
static int in_order(const char *s, const char *const *w)
{
    for (; s != NULL && *w != NULL; w++) {
        s = strstr(s, *w);
        if (s == NULL) printf("  not found, or out of order: %s\n", *w);
        else s += strlen(*w);
    }
    return s != NULL;
}
#define ORDER(...) CHECK(in_order(s, (const char *const[]){ __VA_ARGS__, NULL }))

static void t_paths(void)
{
    const char *s = load(FORK "/basesw/ovi40-h7/Src/main.c");
    /* the start: PC13, then these, before the watchdog, the start count, the rescue, the HAL and the clocks */
    ORDER("\nint main(void)", "Pmr171Power_HoldEarly();", "\n  Pmr171RxLines_Hold();", "Pmr171Hb_Start();", "Pmr171Fault_StartCount(",
          "Pmr171Rescue_Open();", "HAL_Init();", "SystemClock_Config();");
    ORDER("void _Error_Handler(char *file, int line)", "Pmr171RxLines_Hold();", "while(1)", "\n}\n");
    /* the hand-off, a rescue's and an update's: no interrupt can send a word after it, and the block names the lines */
    s = load(FORK "/drivers/pmr171/pmr171_fwprog.c");
    ORDER("static void go(int rescue)", "blk.n_lo_lines = (uint8_t)fwr_lo_lines(rxl_row(", "blk.crc = ", "__disable_irq();",
          "Pmr171RxLines_Hold();", "if (!rescue) {", "SCB_CleanDCache();", "itcm[i] = ", "bx %1");
    /* the writer, before its clocks, its screen and its waits; the select first, after the TX lines */
    s = load(FORK "/drivers/pmr171/fwprog/fwprog_main.c");
    ORDER("\nint main(void)", "h->crc != fw_crc32(", "fpr_start(h);", "} else if (!bad) {", "fpr_update_pins(h);", "fpl_init();", "bt_init();");
    s = load(FORK "/drivers/pmr171/fwprog/fwprog_rescue.c");
    ORDER("{ level(p, n, high); pin(p, n, OUT, 0, 0, 0); }", "static void hold(uint8_t p, uint8_t n, int high)", "RCC->AHB4ENR |= 1u << p;",
          "n, high);", "static void rx_pins(", "h->n_rx_pins", "h->n_lo_lines", "h->lo_lines[i].high", "void fpr_update_pins(",
          "rx_pins(h);", "void fpr_start(const fw_handoff_t *h)\n{\n    rx_pins(h);\n    clocks();");
    /* power-off: with interrupts off, before the clocks change and PC13 goes low */
    s = load(FORK "/hardware/uhsdr_board.c");
    ORDER("void Board_Powerdown()", "Pmr171Expander_PowerOff();", "__disable_irq();", "Pmr171RxLines_Hold();", "HAL_RCC_DeInit();",
          "GPIO_ResetBits(PMR171_FULL_POWER_HOLD_PORT", "for(;;)");
    /* stock-gaps: the start's order: expanders, clock chip, receive chip, BK4819, then the panel */
    ORDER("void Board_InitMinimal()", "Pmr171Expander_Init();", "Pmr171RfPath_Init();", "\n    Osc_Init();", "Pmr171Pll_Init();",
          "Pmr171Bk_Init();", "Pmr171Expander_PanelReset();", "#ifndef PMR171_BOARD\n    // Initialize LO");
    s = load(FORK "/drivers/pmr171/pmr171_expander_glue.c");
    ORDER("void Pmr171Expander_Init(void)", "expander_start_front_off(&pmr171_expanders", "\n}\n");
    /* a fault: after TX off, before the reset (test_fault runs it) */
    s = load(FORK "/drivers/pmr171/pmr171_fault.c");
    ORDER("void Pmr171Fault_Reset(void)", "Pmr171TxProtect_FaultOff();", "Pmr171RxLines_Hold();", "NVIC_SystemReset();");
    /* the boot test image */
    s = load(FORK "/drivers/pmr171/pmr171_boot_test.c");
    ORDER("boot_rx_lines(void)\n{", "RXCHIP_SEL_PIN, GPIO_PIN_SET);", "boot_pin(PMR171_BOOT_RXCHIP_SEL_PORT", "RXCHIP_SCK_PIN, GPIO_PIN_RESET);",
          "RXCHIP_MOSI_PIN, GPIO_PIN_RESET);", "boot_pin(PMR171_BOOT_RXCHIP_SCK_PORT", "boot_pin(PMR171_BOOT_RXCHIP_MOSI_PORT", "\n}\n");
    ORDER("\nint main(void)", "boot_pin(PMR171_BOOT_POWER_HOLD_PORT", "boot_rx_lines();", "HAL_Init();", "boot_clocks();");
    s = load(FORK "/drivers/pmr171/pmr171_boot_pins.h");
    ORDER("RXCHIP_SEL_PORT   GPIOB", "RXCHIP_SEL_PIN    GPIO_PIN_10", "RXCHIP_SCK_PORT   GPIOE", "RXCHIP_SCK_PIN    GPIO_PIN_2",
          "RXCHIP_MOSI_PORT  GPIOE", "RXCHIP_MOSI_PIN   GPIO_PIN_6");
    /* the levels are the ones the receive chip's own set-up rests at */
    s = load(FORK "/drivers/pmr171/pmr171_pll_glue.c");
    ORDER("void Pmr171Pll_Init(void)", "GPIO_SetBits(GPIOB, GPIO_PIN_10);", "g.Pull = GPIO_PULLUP;", "g.Pin = GPIO_PIN_2 | GPIO_PIN_6;",
          "g.Pull = GPIO_PULLDOWN;", "SPI_POLARITY_LOW");
}

int main(void)
{
    t_table();
    t_hold();
    t_wait();
    t_paths();
    printf("rxlines: %d checks, %s (%d failures)\n", checks, fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
