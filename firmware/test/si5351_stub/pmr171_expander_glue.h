/* Host stand-in for the fork's bus glue: the test records the register writes. */
#ifndef PMR171_EXPANDER_GLUE_H
#define PMR171_EXPANDER_GLUE_H
#include <stddef.h>
#include <stdint.h>
int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len);
int Pmr171Si5351_Ready(void);
int Pmr171Si5351_Read(uint8_t reg, uint8_t *val, size_t len);
void Pmr171Expander_WaitMs(unsigned ms);
#endif
