/* dspctl: the DSP key's states behind the DSP panel's on/off rows, and the noise
 * blanker's level when it comes on. Pure logic, so the host tests reach it. */
#ifndef DSPCTL_H
#define DSPCTL_H
#include <stdint.h>

/* The DSP key's states, in UHSDR's DSP_SWITCH_* order (audio_driver.h: the fork checks it). */
enum { DSPCTL_OFF = 0, DSPCTL_NR, DSPCTL_NOTCH, DSPCTL_NR_NOTCH, DSPCTL_MNOTCH, DSPCTL_PEAK };
/* The on/off rows, in uikeys.h's uk_menu_item order from UK_MENU_ANOTCH. */
enum { DSPCTL_I_ANOTCH = 0, DSPCTL_I_MNOTCH, DSPCTL_I_PEAK, DSPCTL_I_NR, DSPCTL_ITEMS };
/* The NB's level (RX NB setting, 0-15) when it comes on at 0, which blanks nothing. */
#define DSPCTL_NB_DEFAULT 6u

int dspctl_is_on(unsigned item, unsigned mode);
/* The state that turns item on or off: NR and the auto notch keep each other. */
unsigned dspctl_mode_for(unsigned item, unsigned mode, int on);
uint8_t dspctl_nb_on_level(uint8_t level);

#endif
