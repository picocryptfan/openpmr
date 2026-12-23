/* A stand-in for libpulse-simple, so the unmodified fldigi reads a file and writes a file instead of a sound card,
 * as fast as it can take them. LD_PRELOAD it. $FEED_CTL is a folder:
 *   play        (written by the driver) the audio's base name; base.<rate>.f32 is read, mono float32
 *   done        (written here) the file has all been read; its content is "ok", or why not
 *   tx.<rate>.f32   what fldigi sends, one channel
 * Between files fldigi gets silence at about real speed. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
struct spec { int format; uint32_t rate; uint8_t channels; };          /* pa_sample_spec */
struct st { int dir; uint32_t rate; unsigned ch; FILE *f; };
static const char *ctl(void) { const char *c = getenv("FEED_CTL"); return c ? c : "/tmp"; }
static void done(const char *s)
{
    char t[600], p[600];
    snprintf(t, sizeof t, "%s/done.t", ctl()); snprintf(p, sizeof p, "%s/done", ctl());
    FILE *f = fopen(t, "w"); if (f) { fputs(s, f); fclose(f); rename(t, p); }
}
void *pa_simple_new(const char *a, const char *b, int dir, const char *c, const char *d, const struct spec *ss,
                    const void *m, const void *at, int *err)
{
    (void)a; (void)b; (void)c; (void)d; (void)m; (void)at;
    struct st *s = calloc(1, sizeof *s);
    s->dir = dir; s->rate = ss->rate; s->ch = ss->channels; if (err) *err = 0;
    return s;
}
void pa_simple_free(struct st *s) { if (s && s->f) { fclose(s->f); if (s->dir == 2) done("ok"); } free(s); }
int pa_simple_read(struct st *s, float *out, size_t bytes, int *err)
{
    const size_t n = bytes / sizeof(float) / s->ch;
    static float x[1 << 16];
    size_t got = 0;
    if (err) *err = 0;
    if (!s->f) {
        char p[600], base[400] = "", q[600];
        snprintf(p, sizeof p, "%s/play", ctl());
        FILE *c = fopen(p, "r");
        if (c) {
            if (!fgets(base, sizeof base, c)) base[0] = '\0';
            fclose(c); unlink(p); base[strcspn(base, "\n")] = '\0';
            snprintf(q, sizeof q, "%s.%u.f32", base, s->rate);
            if (!(s->f = fopen(q, "rb"))) { snprintf(p, sizeof p, "no file at %u", s->rate); done(p); }
        }
    }
    if (s->f) {
        got = fread(x, sizeof(float), n, s->f);
        if (got < n) { fclose(s->f); s->f = NULL; done("ok"); }
    } else usleep((useconds_t)(1e6 * (double)n / s->rate));
    for (size_t i = 0; i < n; i++) for (unsigned c = 0; c < s->ch; c++) out[i * s->ch + c] = i < got ? x[i] : 0.0f;
    return 0;
}
int pa_simple_write(struct st *s, const float *in, size_t bytes, int *err)
{
    if (err) *err = 0;
    if (!s->f) { char p[600]; snprintf(p, sizeof p, "%s/tx.%u.f32", ctl(), s->rate); s->f = fopen(p, "ab"); }
    if (s->f) { for (size_t i = 0; i < bytes / sizeof(float); i += s->ch) fwrite(in + i, sizeof(float), 1, s->f); fflush(s->f); }
    return 0;
}
int pa_simple_drain(struct st *s, int *err) { (void)s; if (err) *err = 0; return 0; }
int pa_simple_flush(struct st *s, int *err) { (void)s; if (err) *err = 0; return 0; }
uint64_t pa_simple_get_latency(struct st *s, int *err) { (void)s; if (err) *err = 0; return 0; }
/* Fl::flush(), FLTK's drawing, left out: nothing looks at the window, and it was over half of fldigi's time. The modems, their
 * settings and the text are untouched (README.md: the same text with and without it). */
void _ZN2Fl5flushEv(void)
{
    static void (*real)(void); static int on = -1;
    if (on < 0) { on = getenv("FEED_DRAW") != NULL; real = (void (*)(void))dlsym(RTLD_NEXT, "_ZN2Fl5flushEv"); }
    if (on && real) real();
}
/* FLTK's draw_image_mono(): with FEED_DRAW set, the last picture of each size kept in $FEED_CTL/draw.WxH. fldigi shows Hell this way. */
void _ZN24Fl_Xlib_Graphics_Driver15draw_image_monoEPKhiiiiii(void *t, const uint8_t *b, int X, int Y, int w, int h, int d, int l)
{
    static void (*real)(void *, const uint8_t *, int, int, int, int, int, int);
    if (!real) real = (void (*)(void *, const uint8_t *, int, int, int, int, int, int))dlsym(RTLD_NEXT, "_ZN24Fl_Xlib_Graphics_Driver15draw_image_monoEPKhiiiiii");
    if (getenv("FEED_DRAW") && d == 1 && l == 0) {
        char p[600]; snprintf(p, sizeof p, "%s/draw.%dx%d", ctl(), w, h);
        FILE *f = fopen(p, "wb"); if (f) { fwrite(b, 1, (size_t)w * (size_t)h, f); fclose(f); }
    }
    if (real) real(t, b, X, Y, w, h, d, l);
}
