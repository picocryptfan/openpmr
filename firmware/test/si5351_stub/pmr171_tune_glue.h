/* Host stand-in for drivers/pmr171/pmr171_tune_glue.h: the limits for an unset model. */
#ifndef PMR171_TUNE_GLUE_H
#define PMR171_TUNE_GLUE_H
#include "rfp_tune.h"
static inline rfp_tune_limits_t Pmr171Tune_Limits(void)
{
    rfp_tune_limits_t l;
    (void)rfp_tune_limits(0xFFu, RFP_TUNE_ANY_A, &l);
    return l;
}
#endif
