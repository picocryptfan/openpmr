#include "dspctl.h"

static int has_nr(unsigned m) { return m == DSPCTL_NR || m == DSPCTL_NR_NOTCH; }
static int has_notch(unsigned m) { return m == DSPCTL_NOTCH || m == DSPCTL_NR_NOTCH; }

int dspctl_is_on(unsigned item, unsigned mode)
{
    switch (item) {
    case DSPCTL_I_ANOTCH: return has_notch(mode);
    case DSPCTL_I_MNOTCH: return mode == DSPCTL_MNOTCH;
    case DSPCTL_I_PEAK:   return mode == DSPCTL_PEAK;
    case DSPCTL_I_NR:     return has_nr(mode);
    default:              return 0;
    }
}

unsigned dspctl_mode_for(unsigned item, unsigned mode, int on)
{
    switch (item) {
    case DSPCTL_I_ANOTCH: return on ? (has_nr(mode) ? DSPCTL_NR_NOTCH : DSPCTL_NOTCH) : (has_nr(mode) ? DSPCTL_NR : DSPCTL_OFF);
    case DSPCTL_I_NR:     return on ? (has_notch(mode) ? DSPCTL_NR_NOTCH : DSPCTL_NR) : (has_notch(mode) ? DSPCTL_NOTCH : DSPCTL_OFF);
    case DSPCTL_I_MNOTCH: return on ? DSPCTL_MNOTCH : DSPCTL_OFF;
    case DSPCTL_I_PEAK:   return on ? DSPCTL_PEAK : DSPCTL_OFF;
    default:              return mode;
    }
}

uint8_t dspctl_nb_on_level(uint8_t level) { return level ? level : (uint8_t)DSPCTL_NB_DEFAULT; }
