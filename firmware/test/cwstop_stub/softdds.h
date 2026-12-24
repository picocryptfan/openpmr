#pragma once
#include <stdint.h>
void softdds_configRunIQ(float *f, uint32_t r, uint8_t s);
void softdds_runIQ(float *i, float *q, uint16_t n);
/* a second tone's own oscillator (#373's keyer) */
typedef struct { uint32_t acc, step; } soft_dds_t;
static inline void softdds_setFreqDDS(soft_dds_t *d, float f, uint32_t rate, uint8_t smooth) { (void)d; (void)f; (void)rate; (void)smooth; }
static inline int16_t softdds_nextSample(soft_dds_t *d) { (void)d; return 1000; }   /* psk.c: its timing is what counts */
static inline void softdds_genIQSingleTone(soft_dds_t *d, float *i, float *q, uint16_t n) { (void)d; softdds_runIQ(i, q, n); }
