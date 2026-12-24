/* SPDX-License-Identifier: GPL-3.0-or-later
 * small-fixes-1: Pmr171Nor_Snapshot and Pmr171Nor_Cfg1, cut from pmr171_nor_glue.c
 * (NORSNAP_FN), on a stubbed SPI2. The CFG1 put back after the frames never has TXDMAEN
 * on once the panel's run is over, keeps the divider it found, and nothing is written to
 * CFG1 while a pixel run may still be in flight. Bit positions as the STM32H7's SPI. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint32_t CR1, CFG1, CFG2, SR; } SPI_TypeDef;
typedef struct { uint32_t MODER; } GPIO_TypeDef;
typedef struct { struct { uint32_t BaudRatePrescaler; } Init; } SPI_HandleTypeDef;
#define SPI_CR1_SPE       (1u << 0)
#define SPI_CFG1_TXDMAEN  (1u << 15)
#define SPI_CFG1_MBR_Pos  28u
#define SPI_CFG1_MBR      (7u << SPI_CFG1_MBR_Pos)
#define NORFLASH_CMD_READ  0x03u
#define NORFLASH_CMD_RDSR1 0x05u
#define NORFLASH_CMD_RDID  0x9Fu
#define NORFLASH_CMD_RES   0xABu
#define NORFLASH_CMD_REMS  0x90u

static SPI_TypeDef spi2;
static GPIO_TypeDef gpio_b, gpio_d, gpio_g, gpio_i;
#define SPI2  (&spi2)
#define GPIOB (&gpio_b)
#define GPIOD (&gpio_d)
#define GPIOG (&gpio_g)
#define GPIOI (&gpio_i)
static SPI_HandleTypeDef hspi2;

typedef struct {
    uint32_t snap_seq;
    int32_t snap_rc[2];
    uint32_t snap_cfg1, snap_cfg2, snap_sr;
    uint16_t snap_pins[8];
    uint8_t snap_rx[2][32];
} pmr171_nor_t;
static volatile pmr171_nor_t pmr171_nor;

static int nor_mbr = -1;
static uint32_t ipsr;        /* non-zero: an interrupt's context */
static int inflight;         /* a panel pixel run in flight */

static uint32_t __get_IPSR(void) { return ipsr; }
static void HAL_Delay(uint32_t ms) { (void)ms; }
static uint16_t Pmr171Nor_Pin(const GPIO_TypeDef *p, unsigned n) { (void)p; return (uint16_t)n; }

/* as Pmr171Dma_Finish once spidma_wait sees the run end */
static void UiLcdHy28_Pmr171_SpiIdle(void)
{
    if (inflight)
    {
        spi2.CR1 &= ~SPI_CR1_SPE;
        spi2.CFG1 &= ~SPI_CFG1_TXDMAEN;
        inflight = 0;
    }
}

static int Pmr171Nor_Xfer(void *ctx, const uint8_t *tx, unsigned ntx, uint8_t *rx, unsigned nrx);

#include NORSNAP_FN

/* as the glue's: refused from an interrupt before its wait, else the wait, then the divider */
static int Pmr171Nor_Xfer(void *ctx, const uint8_t *tx, unsigned ntx, uint8_t *rx, unsigned nrx)
{
    (void)ctx; (void)tx; (void)ntx;
    if (__get_IPSR() != 0)
    {
        return 1;
    }
    UiLcdHy28_Pmr171_SpiIdle();
    if (nor_mbr >= 0)
    {
        Pmr171Nor_Cfg1((SPI2->CFG1 & ~SPI_CFG1_MBR) | ((uint32_t)nor_mbr << SPI_CFG1_MBR_Pos & SPI_CFG1_MBR));
    }
    memset(rx, 0, nrx);
    return 0;
}

static unsigned fails;

static void check(int ok, const char *what)
{
    if (!ok)
    {
        printf("FAIL: %s\n", what);
        fails++;
    }
}

static void run(uint32_t irq, int run_inflight)
{
    const uint32_t found = 2u << SPI_CFG1_MBR_Pos | 7u | (run_inflight ? SPI_CFG1_TXDMAEN : 0u);
    spi2.CFG1 = found;
    spi2.CR1 = run_inflight ? SPI_CR1_SPE : 0u;
    ipsr = irq;
    inflight = run_inflight;
    const uint32_t seq = pmr171_nor.snap_seq;
    Pmr171Nor_Snapshot();
    check(pmr171_nor.snap_seq == seq + 1u, "snapshot counted");
    check(pmr171_nor.snap_cfg1 == found, "snap_cfg1 holds CFG1 as found");
    check(nor_mbr == -1, "divider handed back to the BK4819's");
    if (inflight)
    {
        /* still in flight (refused frames, no wait): CFG1 left exactly as the run set it */
        check(spi2.CFG1 == found && (spi2.CR1 & SPI_CR1_SPE) != 0, "no CFG1 write under a run in flight");
    }
    else
    {
        check((spi2.CFG1 & SPI_CFG1_TXDMAEN) == 0, "TXDMAEN off after the run ended");
        check(spi2.CFG1 == (found & ~SPI_CFG1_TXDMAEN), "CFG1 put back as found, divider included");
    }
}

int main(void)
{
    run(0u, 0);   /* no pixel run */
    run(0u, 1);   /* a pixel run in flight at the start: the 21 Dec case */
    run(3u, 1);   /* from an interrupt, a run in flight: every frame refused */
    run(3u, 0);
    printf("nor snapshot: 4 runs, %u fails\n", fails);
    return fails != 0;
}
