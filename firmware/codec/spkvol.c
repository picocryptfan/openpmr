/* spkvol: see spkvol.h. */
#include "spkvol.h"

/* dB under the top, steps 1-30: 1 dB steps from -50 to -40, 2 dB to -6, then 3 dB. */
static const int8_t att_db[SPKVOL_STEPS + 1u] = {
    SPKVOL_ATT_MUTE,
    -50, -49, -48, -47, -46, -45, -44, -43, -42, -41, -40,  /* 1-11 */
    -38, -36, -34, -32, -30, -28, -26, -24, -22, -20,       /* 12-21 */
    -18, -16, -14, -12, -10, -8, -6, -3, 0                  /* 22-30 */
};

int spkvol_att_db(uint8_t step)
{
    if (step > SPKVOL_STEPS)
        step = SPKVOL_STEPS;
    return att_db[step];
}

/* 10^(db / 20) for db <= 0, in 1 dB factors. */
static float db_gain(int db)
{
    float g = 1.0f;
    for (; db < 0; db++)
        g *= 0.89125094f;
    return g;
}

static uint8_t reg_for(int db)
{
    int r = (int)SPKVOL_REG_0DB + db;
    if (r > (int)SPKVOL_REG_0DB + 6)
        r = (int)SPKVOL_REG_0DB + 6;
    if (r <= (int)SPKVOL_REG_MUTE)
        r = (int)SPKVOL_REG_MUTE;
    return (uint8_t)r;
}

void spkvol_map(uint8_t step, spkvol_t *out)
{
    int att = spkvol_att_db(step);

    out->amp_mode = SPKVOL_AMP_MODE;
    if (att == SPKVOL_ATT_MUTE) {
        out->spk_reg = SPKVOL_REG_MUTE;
        out->line_reg = SPKVOL_REG_MUTE;
        out->soft_gain = 1.0f;
        return;
    }
    /* The speaker: the sample gain comes down first (6.65 is 16.46 dB), then the
     * register in whole dB, with the 0.46 dB left in the sample gain. */
    int codec_db = SPKVOL_TOP_SPK_DB + 16 + att;
    if (codec_db > SPKVOL_TOP_SPK_DB)
        codec_db = SPKVOL_TOP_SPK_DB;
    out->spk_reg = reg_for(codec_db);
    out->soft_gain = SPKVOL_TOP_SOFT * db_gain(att - (codec_db - SPKVOL_TOP_SPK_DB));
    out->line_reg = reg_for(SPKVOL_TOP_LINE_DB + att);
}

void spkvol_map_hvol(uint8_t step, uint8_t hvol, spkvol_t *out)
{
    spkvol_map(step, out);
    if (hvol < SPKVOL_HVOL_MIN)
        hvol = SPKVOL_HVOL_MIN;
    if (hvol > SPKVOL_HVOL_MAX)
        hvol = SPKVOL_HVOL_MAX;
    const int att = spkvol_att_db(step);
    if (att != SPKVOL_ATT_MUTE)
        out->line_reg = reg_for(SPKVOL_TOP_LINE_DB + ((int)hvol - (int)SPKVOL_HVOL_REF) + att);
}

int spkvol_hvol_load(uint8_t *hvol, uint8_t *mark)
{
    if (*mark >= SPKVOL_HVOL_MARK)
        return 0;
    *hvol = SPKVOL_HVOL_REF;
    *mark = SPKVOL_HVOL_MARK;
    return 1;
}
