/* SPDX-License-Identifier: GPL-3.0-or-later
 * A stand-in for libpulse-simple, so the unmodified fldigi reads a file and writes a file instead of a sound card. LD_PRELOAD it.
 * Why it is more than a file reader (fldigi 4.2.06's own source): the decoder's thread hands every character to the window's thread as
 * a request, in a queue of 8192 places shared with its meter, scope and waterfall requests (qrunner.h, REQ_ASYNC: request()'s "no room" is not
 * looked at, so what doesn't fit is lost), and the signal strength behind RTTY's squelch and AFC and NAVTEX's is worked out by the
 * window's thread (waterfall.cxx, processFFT). A sound card is slow enough for neither to matter; a file isn't. So here the two
 * threads go in step: no block of sound is handed over before the window's thread has done every request of the block before, and the
 * first request of a block (the waterfall's) is done before the decoder goes on. It counts what was asked and done, and waits for
 * no clock.
 * $FEED_CTL is a folder:
 *   arm         (the driver) the next time fldigi begins to listen it gets nothing until "play" or "disarm": a mode chosen after "arm" is
 *               a new modem, and its first sample is the file's first
 *   gated       (written here) it is waiting there
 *   flowing     (written here) fldigi has begun to listen without "arm"
 *   play        (the driver) the audio's base name; base.<rate>.f32 is read, mono float32, then 2 s of silence
 *   hold        (written here, every 20 s of sound) all text so far is in fldigi's buffer (4096 characters: it empties itself when full);
 *               the driver takes it and removes this
 *   done        (written here) the file has been worked and its text is all there; its content is "ok", or why not
 *   stats       (written here) blocks, requests, the most ever waiting
 *   tx.<rate>.f32   what fldigi sends, one channel
 * Between files fldigi gets silence at about real speed. FEED_FREE=1: not in step, as before 24 Dec 2026 (to show the loss);
 * with FEED_REAL=1 as well, each block takes as long as it lasts, as from a sound card. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
struct spec { int format; uint32_t rate; uint8_t channels; };          /* pa_sample_spec */
struct st { int dir; uint32_t rate; unsigned ch; FILE *f; int gate, told; };

/* ---- in step: what the listening thread asked (one byte each down a pipe) against what the window's thread has done */
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int peer[1024];                          /* a pipe's reading end by its writing end, +1 */
static int wfd = -1, rfd = -1;                  /* the listening thread's own pipe */
static unsigned long askedv[1024], takenv[1024], settled, most, late;   /* from the first byte on, whoever's pipe it is */
#define asked askedv[wfd]
#define taken takenv[rfd]
static uintptr_t depth;                         /* the stack where the window's thread last took requests */
static __thread int listener, first;            /* this thread listens; the next request is a block's first */
static int playing, free_run = -1;
int pipe(int p[2])
{
    int r = (int)syscall(SYS_pipe, p);
    if (!r && p[1] < 1024) peer[p[1]] = p[0] + 1;
    return r;
}
static void settle(void)
{
    if (free_run || rfd < 0) return;
    pthread_mutex_lock(&mu);
    for (int k = 0; settled < asked; k++) {     /* 3000 waits of 0.1 s, not a time of day: a held container loses one */
        if (k == 3000) { late++; break; }
        struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_nsec += 100000000; if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; t.tv_sec++; }
        pthread_cond_timedwait(&cv, &mu, &t);
    }
    pthread_mutex_unlock(&mu);
}
ssize_t write(int fd, const void *b, size_t n)
{
    const int mine = n == 1 && fd >= 0 && fd < 1024 && peer[fd] && *(const char *)b == '\0';
    if (mine) {                                 /* counted before it is sent, so it can't be taken uncounted */
        pthread_mutex_lock(&mu); askedv[fd]++;
        if (listener && wfd < 0) { wfd = fd; rfd = peer[fd] - 1; }
        if (fd == wfd && asked - taken > most) most = asked - taken;
        pthread_mutex_unlock(&mu);
    }
    ssize_t r = syscall(SYS_write, fd, b, n); int e = errno;
    if (mine && listener && fd == wfd && playing && first) { first = 0; settle(); }
    errno = e; return r;
}
ssize_t read(int fd, void *b, size_t n)
{
    ssize_t r = syscall(SYS_read, fd, b, n);
    if (r > 0 && fd >= 0 && fd < 1024 && n == 8192) { int e = errno; pthread_mutex_lock(&mu); takenv[fd] += (unsigned long)r; if (fd == rfd) depth = (uintptr_t)__builtin_frame_address(0); pthread_mutex_unlock(&mu); errno = e; }
    return r;
}
ssize_t __read_chk(int fd, void *b, size_t n, size_t m) { (void)m; return read(fd, b, n); }
/* FLTK's wait for events, its set holding the pipe: everything taken has been done, unless this is a wait inside one of those requests
 * (its stack is deeper than where they were taken) */
int select(int n, fd_set *r, fd_set *w, fd_set *x, struct timeval *t)
{
    if (rfd >= 0 && rfd < n && r && FD_ISSET(rfd, r)) {
        pthread_mutex_lock(&mu);
        if (settled != taken && (uintptr_t)__builtin_frame_address(0) >= depth) { settled = taken; pthread_cond_broadcast(&cv); }
        pthread_mutex_unlock(&mu);
    }
    return (int)syscall(SYS_select, n, r, w, x, t);
}

/* fldigi's get_rx_data(): strcpy of its 4096 characters, so whatever follows a NUL never reaches the driver (it does reach the window). Each NUL
 * before the last character comes as 1, which no count looks at. Only for a buffer of that size; the size is what its compiler gave */
char *__strcpy_chk(char *d, const char *s, size_t n)
{
    size_t k = strlen(s);
    if (n == 4097) { size_t z = 4096; while (z && !s[z - 1]) z--; for (k = 0; k < z; k++) d[k] = s[k] ? s[k] : 1; d[z] = 0; return d; }
    if (k >= n) abort();
    memcpy(d, s, k + 1); return d;
}

/* ---- the sound */
static const char *ctl(void) { const char *c = getenv("FEED_CTL"); return c ? c : "/tmp"; }
static void nap(long us) { struct timespec t = { us / 1000000, us % 1000000 * 1000 }; nanosleep(&t, NULL); }
static int there(const char *n, int rm) { char p[600]; snprintf(p, sizeof p, "%s/%s", ctl(), n); int y = !access(p, F_OK); if (y && rm) unlink(p); return y; }
static void put(const char *n, const char *s)
{
    char t[600], p[600]; snprintf(t, sizeof t, "%s/%s.t", ctl(), n); snprintf(p, sizeof p, "%s/%s", ctl(), n);
    FILE *f = fopen(t, "w"); if (f) { fputs(s, f); fclose(f); rename(t, p); }
}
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
void pa_simple_free(struct st *s) { if (s && s->f) { fclose(s->f); if (s->dir == 2) { playing = 0; done("the stream was closed before the file's end"); } } free(s); }
int pa_simple_read(struct st *s, float *out, size_t bytes, int *err)
{
    const size_t n = bytes / sizeof(float) / s->ch;
    static float x[1 << 16]; static unsigned long blocks, since, tail, a0, l0; static int real;
    size_t got = 0;
    if (err) *err = 0;
    if (free_run < 0) { free_run = getenv("FEED_FREE") != NULL; real = getenv("FEED_REAL") != NULL; }
    listener = 1;
    if (s->gate) { s->gate = 0; s->told = 1; put("gated", "yes"); long k = 0; while (!there("play", 0) && !there("disarm", 1)) { if (++k > 1800000) { done("nothing to play came for an hour"); break; } nap(2000); } there("gated", 1); }
    if (!s->told && !s->gate) { s->told = 1; put("flowing", "yes"); }
    if (playing) settle();                      /* the block before is worked, and its text is in the window */
    if (playing && !s->f && !tail) {
        char p[200]; playing = 0;
        snprintf(p, sizeof p, "%lu blocks of %zu, %lu requests, at most %lu waiting, %lu waits given up\n", blocks, n, rfd < 0 ? 0 : asked - a0, most, late - l0); put("stats", p);
        done(rfd < 0 ? "fldigi's requests were never seen" : late != l0 ? "the window's thread did not keep step" : "ok");
    }
    if (!s->f && !playing) {
        char p[600], base[400] = "", q[600];
        snprintf(p, sizeof p, "%s/play", ctl());
        FILE *c = fopen(p, "r");
        if (c) {
            if (!fgets(base, sizeof base, c)) base[0] = '\0';
            fclose(c); unlink(p); base[strcspn(base, "\n")] = '\0';
            snprintf(q, sizeof q, "%s.%u.f32", base, s->rate);
            if (!(s->f = fopen(q, "rb"))) { snprintf(p, sizeof p, "no file at %u", s->rate); done(p); }
            else { playing = 1; blocks = since = 0; most = 0; a0 = rfd < 0 ? 0 : asked; l0 = late; tail = (2 * s->rate + n - 1) / n; }
        }
    }
    if (playing) {
        if (since * n >= 20 * s->rate) { since = 0; put("hold", "yes"); for (long k = 0; there("hold", 0); k++) { if (k > 1200000) { late++; break; } nap(1000); } }
        since++; blocks++; if (real) nap((long)(1e6 * (double)n / s->rate));
        if (s->f) { got = fread(x, sizeof(float), n, s->f); if (got < n) { fclose(s->f); s->f = NULL; } } else tail--;
    } else nap((long)(1e6 * (double)n / s->rate));
    for (size_t i = 0; i < n; i++) for (unsigned c = 0; c < s->ch; c++) out[i * s->ch + c] = i < got ? x[i] : 0.0f;
    first = 1; return 0;
}
int pa_simple_write(struct st *s, const float *in, size_t bytes, int *err)
{
    struct stat z;
    if (err) *err = 0;
    if (s->f && (fstat(fileno(s->f), &z) || !z.st_nlink)) { fclose(s->f); s->f = NULL; }   /* the driver took the last one away: a new file */
    if (!s->f) { char p[600]; snprintf(p, sizeof p, "%s/tx.%u.f32", ctl(), s->rate); s->f = fopen(p, "ab"); }
    if (s->f) { for (size_t i = 0; i < bytes / sizeof(float); i += s->ch) fwrite(in + i, sizeof(float), 1, s->f); fflush(s->f); }
    return 0;
}
int pa_simple_drain(struct st *s, int *err) { (void)s; if (err) *err = 0; return 0; }
int pa_simple_flush(struct st *s, int *err) { (void)s; if (err) *err = 0; return 0; }
/* asked once each time fldigi begins to listen, after the modem is made ready and before the first sample (trx.cxx, RXscard->flush) */
uint64_t pa_simple_get_latency(struct st *s, int *err)
{
    if (s && s->dir == 2) { s->gate = there("arm", 1); s->told = 0; }
     if (err) *err = 0;
    return 0;
}
/* Fl::flush(), FLTK's drawing, left out: nothing looks at the window. FLTK calls it from inside its own library, where a stand-in here is
 * never reached (counted: 3 calls in 11172 blocks), so its first byte is made a "return". FEED_DRAW=1 keeps it. */
__attribute__((constructor)) static void nodraw(void)
{
    uint8_t *f = dlsym(RTLD_DEFAULT, "_ZN2Fl5flushEv"); const uintptr_t pg = (uintptr_t)sysconf(_SC_PAGESIZE);
    if (!f || getenv("FEED_DRAW")) return;
    void *p = (void *)((uintptr_t)f & ~(pg - 1));
    if (!mprotect(p, pg, PROT_READ | PROT_WRITE | PROT_EXEC)) { *f = 0xC3; mprotect(p, pg, PROT_READ | PROT_EXEC); }
}
/* FLTK's draw_image_mono(): with FEED_DRAW set, the last picture of each size kept in $FEED_CTL/draw.WxH. fldigi shows Hell this way. */
void _ZN23Fl_Xlib_Graphics_Driver15draw_image_monoEPKhiiiiii(void *t, const uint8_t *b, int X, int Y, int w, int h, int d, int l)
{
    static void (*real)(void *, const uint8_t *, int, int, int, int, int, int);
    if (!real) real = (void (*)(void *, const uint8_t *, int, int, int, int, int, int))dlsym(RTLD_NEXT, "_ZN23Fl_Xlib_Graphics_Driver15draw_image_monoEPKhiiiiii");
    if (getenv("FEED_DRAW") && d == 1 && l == 0) {
        char p[600]; snprintf(p, sizeof p, "%s/draw.%dx%d", ctl(), w, h);
        FILE *f = fopen(p, "wb"); if (f) { fwrite(b, 1, (size_t)w * (size_t)h, f); fclose(f); }
    }
    if (real) real(t, b, X, Y, w, h, d, l);
}
