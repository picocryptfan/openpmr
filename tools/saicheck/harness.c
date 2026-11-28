/*  saicheck harness: runs the fork's PMR-171 SAI start-up (drivers/pmr171/pmr171_sai.c)
 *  and the stock firmware's, as traced in docs/hardware-reference.md (Audio and IQ
 *  stream), through the fork's own HAL on the host, and prints the SAI2 registers, the
 *  DMA set-up and the pins each leaves.  check.py compares the two.
 *  Usage: harness ours|stock */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stm32h7xx_hal.h"
#include "pmr171_sai.h"

uint32_t saicheck_sai2[256];
uint32_t saicheck_rcc[512];
uint32_t SystemCoreClock = 400000000U;
SAI_HandleTypeDef hsai_BlockA1, hsai_BlockB1, hsai_BlockA2, hsai_BlockB2;
DMA_HandleTypeDef hdma_sai2_a, hdma_sai2_b;
static int stock;
static char pins[2][160];
static int npins;

void _Error_Handler(char* file, int line) { printf("error %s:%d\n", file, line); exit(2); }
uint32_t HAL_GetTick(void) { static uint32_t t; return t++; }
uint32_t HAL_RCCEx_GetPeriphCLKFreq(uint32_t clk) { return clk == RCC_PERIPHCLK_SAI2 ? 12288000U : 0U; }
HAL_StatusTypeDef HAL_DMA_Init(DMA_HandleTypeDef* h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_DeInit(DMA_HandleTypeDef* h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_Start_IT(DMA_HandleTypeDef* h, uint32_t s, uint32_t d, uint32_t n)
{ (void)h; (void)s; (void)d; (void)n; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_Abort(DMA_HandleTypeDef* h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_Abort_IT(DMA_HandleTypeDef* h) { (void)h; return HAL_OK; }
uint32_t HAL_DMA_GetError(DMA_HandleTypeDef* h) { (void)h; return 0; }
void HAL_GPIO_DeInit(GPIO_TypeDef* p, uint32_t pin) { (void)p; (void)pin; }

void HAL_GPIO_Init(GPIO_TypeDef* port, GPIO_InitTypeDef* g)
{
    int n = 0;
    char* s = pins[npins++ & 1];
    n += sprintf(s, "P%c", 'A' + (int)(((uintptr_t)port - GPIOA_BASE) / 0x400));
    for (int i = 0; i < 16; i++)
    {
        if (g->Pin & (1U << i)) { n += sprintf(s + n, " %d", i); }
    }
    sprintf(s + n, " mode %lu pull %lu speed %lu af %lu", (unsigned long)g->Mode, (unsigned long)g->Pull,
            (unsigned long)g->Speed, (unsigned long)g->Alternate);
}

/* The stock's HAL_SAI_MspInit for SAI2 (pin-map rows PI4-PI7 and PA0). */
static void stock_msp(SAI_HandleTypeDef* hsai)
{
    GPIO_InitTypeDef g = { 0 };
    int a = hsai->Instance == SAI2_Block_A;
    DMA_HandleTypeDef* d = a ? &hdma_sai2_a : &hdma_sai2_b;
    __HAL_RCC_SAI2_CLK_ENABLE();
    g.Pin = a ? 0xF0 : 0x01;
    g.Mode = 2;
    g.Alternate = 10;
    HAL_GPIO_Init(a ? GPIOI : GPIOA, &g);
    d->Instance = a ? DMA2_Stream6 : DMA2_Stream2;
    d->Init.Request = a ? 89 : 90;
    d->Init.Direction = a ? 0x40 : 0;
    d->Init.PeriphInc = 0;
    d->Init.MemInc = 0x400;
    d->Init.PeriphDataAlignment = 0x800;
    d->Init.MemDataAlignment = 0x2000;
    d->Init.Mode = 0x100;
    d->Init.Priority = 0;
    d->Init.FIFOMode = 4;
    d->Init.FIFOThreshold = 3;
    d->Init.MemBurst = 0;
    d->Init.PeriphBurst = 0;
    HAL_DMA_Init(d);
    hsai->hdmarx = d;
    hsai->hdmatx = d;
}

void HAL_SAI_MspInit(SAI_HandleTypeDef* hsai)
{
    if (stock) { stock_msp(hsai); } else { Pmr171Sai_MspInit(hsai); }
}

/* The stock's SAI2 init (16-bit) and its switch to 32-bit before the DMA starts. */
static void stock_init(void)
{
    SAI_HandleTypeDef* h[2] = { &hsai_BlockA2, &hsai_BlockB2 };
    hsai_BlockA2.Instance = SAI2_Block_A;
    hsai_BlockA2.Init.AudioMode = 0;          /* master transmitter */
    hsai_BlockA2.Init.AudioFrequency = 48000;
    hsai_BlockB2.Instance = SAI2_Block_B;
    hsai_BlockB2.Init.AudioMode = 3;          /* slave receiver */
    hsai_BlockB2.Init.Synchro = 1;            /* synchronous to block A */
    for (int i = 0; i < 2; i++) { HAL_SAI_InitProtocol(h[i], 0, 0, 2); }
    for (int i = 0; i < 2; i++)
    {
        h[i]->hdmarx->Init.PeriphDataAlignment = 0x1000;
        h[i]->hdmarx->Init.MemDataAlignment = 0x4000;
        HAL_DMA_Init(h[i]->hdmarx);
        HAL_SAI_InitProtocol(h[i], 0, 3, 2);
    }
}

static void dump(const char* name, SAI_HandleTypeDef* h, int pin_slot)
{
    SAI_Block_TypeDef* b = h->Instance;
    DMA_InitTypeDef* d = &h->hdmarx->Init;
    int stream = (int)(((uintptr_t)h->hdmarx->Instance - DMA2_Stream0_BASE) / 0x18);
    printf("%s CR1 0x%08lx\n%s CR2 0x%08lx\n%s FRCR 0x%08lx\n%s SLOTR 0x%08lx\n", name,
           (unsigned long)b->CR1, name, (unsigned long)b->CR2, name, (unsigned long)b->FRCR, name,
           (unsigned long)b->SLOTR);
    printf("%s DMA stream DMA2_%d request %lu direction 0x%lx pinc 0x%lx minc 0x%lx palign 0x%lx "
           "malign 0x%lx mode 0x%lx priority 0x%lx fifo 0x%lx threshold 0x%lx bursts 0x%lx 0x%lx\n",
           name, stream, (unsigned long)d->Request, (unsigned long)d->Direction, (unsigned long)d->PeriphInc,
           (unsigned long)d->MemInc, (unsigned long)d->PeriphDataAlignment, (unsigned long)d->MemDataAlignment,
           (unsigned long)d->Mode, (unsigned long)d->Priority, (unsigned long)d->FIFOMode,
           (unsigned long)d->FIFOThreshold, (unsigned long)d->MemBurst, (unsigned long)d->PeriphBurst);
    printf("%s pins %s\n", name, pins[pin_slot]);
}

int main(int argc, char** argv)
{
    if (argc != 2 || (strcmp(argv[1], "ours") && strcmp(argv[1], "stock"))) { return 1; }
    stock = !strcmp(argv[1], "stock");
    if (stock) { stock_init(); }
    else
    {
        Pmr171Sai_Init();
#ifndef SAICHECK_NEGTEST /* the negative test leaves the stream at 16 bits, as OVI40 starts it */
        Pmr171Sai_Set32Bits();
#endif
    }
    dump("SAI2A", &hsai_BlockA2, 0);
    dump("SAI2B", &hsai_BlockB2, 1);
    printf("SAI2 GCR 0x%08lx\nSAI1 used %d\nRCC APB2ENR 0x%08lx\n", (unsigned long)SAI2->GCR,
           hsai_BlockA1.Instance != NULL || hsai_BlockB1.Instance != NULL,
           (unsigned long)RCC->APB2ENR);
    return 0;
}
