/* panelsim main scene: the values the scene sets in the stubs */
#ifndef PANELSIM_SIM_MAIN_H
#define PANELSIM_SIM_MAIN_H
#include <stdint.h>
extern float sim_adc_volts;     /* the supply voltage the ADC stub reports */
extern unsigned sim_relay_writes; /* exp 5 and 6 writes and bus writes the stubs saw (the T scenes) */
#endif
