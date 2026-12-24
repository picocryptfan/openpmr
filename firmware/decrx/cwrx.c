/* CW receive: see textrx.h */
#include <math.h>
#include <string.h>
#include "textrx.h"

void textrx_nco_set(struct textrx_nco *o, float hz, float fs)
{
    const float w = 6.28318531f * hz / fs;
    o->dc = cosf(w); o->ds = sinf(w);
    if (o->c == 0.0f && o->s == 0.0f) { o->c = 1.0f; o->s = 0.0f; }
}

static const struct { char el[8]; char txt[5]; } MORSE[] = {
    {".-", "A"}, {"-...", "B"}, {"-.-.", "C"}, {"-..", "D"}, {".", "E"}, {"..-.", "F"}, {"--.", "G"},
    {"....", "H"}, {"..", "I"}, {".---", "J"}, {"-.-", "K"}, {".-..", "L"}, {"--", "M"}, {"-.", "N"},
    {"---", "O"}, {".--.", "P"}, {"--.-", "Q"}, {".-.", "R"}, {"...", "S"}, {"-", "T"}, {"..-", "U"},
    {"...-", "V"}, {".--", "W"}, {"-..-", "X"}, {"-.--", "Y"}, {"--..", "Z"},
    {"-----", "0"}, {".----", "1"}, {"..---", "2"}, {"...--", "3"}, {"....-", "4"},
    {".....", "5"}, {"-....", "6"}, {"--...", "7"}, {"---..", "8"}, {"----.", "9"},
    {".-.-.-", "."}, {"--..--", ","}, {"..--..", "?"}, {"-..-.", "/"}, {"-...-", "="}, {".-.-.", "+"},
    {"-....-", "-"}, {"-.--.", "("}, {"-.--.-", ")"}, {".----.", "'"}, {"---...", ":"}, {"-.-.-.", ";"},
    {".-..-.", "\""}, {".--.-.", "@"}, {"-.-.--", "!"}, {"...-.-", "<SK>"}, {".-...", "<AS>"},
};

const char *cwrx_lookup(const char *el)
{
    for (size_t i = 0; i < sizeof MORSE / sizeof MORSE[0]; i++)
        if (strcmp(MORSE[i].el, el) == 0) return MORSE[i].txt;
    return NULL;
}

void cwrx_set_pitch(struct cwrx *d, float pitch_hz) { textrx_nco_set(&d->nco, pitch_hz, (float)TEXTRX_FS); }

void cwrx_init(struct cwrx *d, float pitch_hz, uint8_t wpm, textrx_char_cb out, void *user)
{
    memset(d, 0, sizeof *d);
    d->out = out; d->user = user;
    cwrx_set_pitch(d, pitch_hz);
    d->alpha = 1.0f - expf(-6.28318531f * 40.0f / (float)CWRX_STEP_HZ);
    if (wpm < CWRX_WPM_MIN) wpm = CWRX_WPM_MIN;
    if (wpm > CWRX_WPM_MAX) wpm = CWRX_WPM_MAX;
    d->dit = 1.2f * (float)CWRX_STEP_HZ / (float)wpm;
    d->block = 88u; d->noise = true; d->spike = CWRX_SPIKE_OFF;
}

void cwrx_settings(struct cwrx *d, uint8_t block, bool noise, uint8_t spike)
{
    if (block < 8u) block = 8u;
    if (block > 128u) block = 128u;
    if (block != d->block) {
        d->block = block;
        d->alpha = 1.0f - expf(-6.28318531f * 40.0f * 88.0f / (float)block / (float)CWRX_STEP_HZ);   /* key: block */
    }
    d->noise = noise; d->spike = spike;
}

uint8_t cwrx_wpm(const struct cwrx *d) { return (uint8_t)(1.2f * (float)CWRX_STEP_HZ / d->dit + 0.5f); }

static void put(struct cwrx *d, const char *t) { while (*t) d->out(d->user, *t++); }

static void end_char(struct cwrx *d)
{
    if (d->nel && d->nel <= CWRX_EL_MAX) {
        d->el[d->nel] = '\0';
        const char *t = cwrx_lookup(d->el);
        if (t) { put(d, t); d->word = true; }
    }
    d->nel = 0;
}

/* a mark of len steps ended: a dit or a dah, and the speed moved toward it */
static void element(struct cwrx *d, float len)
{
    const float lo = 1.2f * (float)CWRX_STEP_HZ / (float)CWRX_WPM_MAX, hi = 1.2f * (float)CWRX_STEP_HZ / (float)CWRX_WPM_MIN;
    if (len > 6.0f * hi) { d->nel = CWRX_EL_MAX + 1u; return; }   /* over twice a dah at 5 WPM: a carrier */
    /* a dit next to a dah (a ratio of 2 to 4.5) gives the speed at once: from a wrong guess in two or three elements */
    const float s = fminf(len, d->plen), l = fmaxf(len, d->plen);
    d->plen = len;
    if (s > 0.0f && l > 2.0f * s && l < 4.5f * s) d->dit += 0.7f * (0.5f * (s + l / 3.0f) - d->dit);   /* key: pair */
    const bool dah = len >= 2.0f * d->dit;
    d->dit += 0.25f * ((dah ? len / 3.0f : len) - d->dit);              /* key: speed */
    if (d->dit < lo) d->dit = lo;
    if (d->dit > hi) d->dit = hi;
    if (d->nel < CWRX_EL_MAX) d->el[d->nel] = dah ? '-' : '.';
    if (d->nel <= CWRX_EL_MAX) d->nel++;
}

static void step(struct cwrx *d, float i, float q)
{
    d->l1i += d->alpha * (i - d->l1i); d->l1q += d->alpha * (q - d->l1q);
    d->l2i += d->alpha * (d->l1i - d->l2i); d->l2q += d->alpha * (d->l1q - d->l2q);
    const float a = sqrtf(d->l2i * d->l2i + d->l2q * d->l2q);
    if (d->warm < 50u) {                /* the first 100 ms: the floor only, from whatever is there */
        d->warm++;
        d->nf += (d->warm < 50u ? 0.1f : 0.0f) * (a - d->nf) + 1e-30f;
        d->peak = d->nf;
        return;
    }
    /* on at half way from the floor to the signal, never under 3 times the floor; off at 60 % of that */
    const float hi = d->nf + fmaxf(0.5f * (d->peak - d->nf), 2.0f * d->nf);   /* key: floor */
    const float lo = d->nf + 0.6f * (hi - d->nf);
    d->raw = a > (d->raw ? lo : hi);
    if (d->raw) d->peak += 0.05f * (fminf(a, 2.0f * d->peak) - d->peak);      /* a crash moves it 5 % a step at most */
    else {
        d->nf += 0.01f * (fminf(a, 2.0f * d->nf) - d->nf);                    /* key: qrn */
        d->peak += 0.0005f * (d->nf - d->peak);
    }
    /* a change counts once it has held for a quarter dit (2 to 6 steps): shorter crashes and drop-outs are lost */
    float deb = 0.25f * d->dit;
    if (deb < 2.0f) deb = 2.0f;
    if (deb > 6.0f) deb = 6.0f;
    if (!d->noise) deb = 1.0f;                                                 /* key: noise */
    if (d->spike == CWRX_SPIKE_SPIKE) deb = fmaxf(deb, (float)((8u * d->block) / CWRX_DEC) + 1.0f);   /* key: spike */
    else if (d->spike == CWRX_SPIKE_SHORT) deb = fmaxf(deb, d->dit / 3.0f);   /* key: short */
    d->run++;
    if (d->raw != d->mark) d->pend++; else d->pend = 0;
    if ((float)d->pend >= deb) {
        const uint32_t len = d->run - d->pend;
        if (d->mark) element(d, (float)len);
        d->mark = d->raw; d->run = d->pend; d->pend = 0;
    }
    if (!d->mark) {
        if (d->nel && (float)d->run >= 2.0f * d->dit) end_char(d);
        if (d->word && (float)d->run >= 5.0f * d->dit) { d->out(d->user, ' '); d->word = false; }
    }
}

/* One more blanked sample. After 8 ms in a row, longer than most crashes, the blanker looks at what it holds back: if a
 * quarter of that energy lies within about 100 Hz of the pitch (a tone gives half, noise about a twentieth) it is a station
 * coming up after a quiet spell, and the blanker lets go; if not, it goes on, 104 ms at most. Letting go sets the mean
 * size to what the input is now. */
static void blanked(struct cwrx *d, float v)
{
    d->bi += v * d->nco.c; d->bq -= v * d->nco.s; d->be += v * v;
    d->blank--; d->bn++;
    if (d->bn % (CWRX_BLANK_RUN / 2u) == 0u) { d->bt += d->bi * d->bi + d->bq * d->bq; d->bi = d->bq = 0.0f; }
    if (d->bn % CWRX_BLANK_RUN == 0u) {
        if (d->bt > 0.25f * (float)(CWRX_BLANK_RUN / 2u) * d->be || d->bn >= 13u * CWRX_BLANK_RUN) {   /* key: station */
            const float now = 0.8f * sqrtf(d->be / (float)CWRX_BLANK_RUN);
            if (now > 100.0f * d->lvl) d->warm = 0;               /* up from silence, not from noise: the floor is learned again */
            d->lvl = fmaxf(d->lvl, now);
            d->blank = 0;
        }
        d->bt = d->be = 0.0f;
    }
    if (!d->blank) { d->bn = 0; d->bi = d->bq = d->bt = d->be = 0.0f; }
}

void cwrx_feed(struct cwrx *d, const float *x, size_t n)
{
    for (size_t j = 0; j < n; j++) {
        /* a blanker: a sample over 8 times the input's mean size is a crash, blanked with the 2 ms after it;
         * the mean rises fast and falls slowly, so a keyed signal keeps it */
        const float ax = fabsf(x[j]);
        if (d->lvl <= 0.0f) d->lvl = ax + 1e-30f;
        if (ax > 8.0f * d->lvl) d->blank = 24u;                   /* key: blank */
        float v = x[j];
        if (d->blank) { blanked(d, v); v = 0.0f; }
        else d->lvl += (ax > d->lvl ? 1e-3f : 1e-4f) * (fminf(ax, 4.0f * d->lvl) - d->lvl);
        d->ai += v * d->nco.c; d->aq -= v * d->nco.s;
        textrx_nco_step(&d->nco);
        if (++d->k >= CWRX_DEC) { step(d, d->ai, d->aq); d->ai = d->aq = 0.0f; d->k = 0; }
    }
}
