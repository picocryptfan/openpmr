/* SPDX-License-Identifier: GPL-3.0-or-later
 * flash-700d: FreeDV 700D's codebooks, packed in the flash and in the mode arena while 700D is on.
 *  1. every float unpacked is the plain table's, bit for bit (codebooknewamp1.c, which the image doesn't hold);
 *  2. the fork's own codec sends and receives the same samples to the same bits from either, and opens without them;
 *  3. pmr171_fdv700.c on the real arena: who gets it, who is refused, nothing given back while keyed;
 *  4. FreeDv_HandleFreeDv (cut out of freedv_uhsdr.c): the codec is never run without the books.
 */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "uhsdr_board.h"
#include "freedv_uhsdr.h"
#include "arena.h"
#include "freedv_api.h"
#include "pmr171_fdv.h"
#include "pmr171_fdv_cb.h"
#define newamp1vq_cb plain_cb           /* the plain tables under another name, const as they were */
#undef PMR171_BOARD
#include "codebooknewamp1.c"
#undef newamp1vq_cb
extern struct lsp_codebook newamp1vq_cb[];

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

struct stub_ts ts;
struct stub_dwt stub_dwt;
freedv_conf_t freedv_conf;
struct freedv *f_FREEDV;
static int cat_ptt, tuner_busy, cw_held, sweep_cw;
int CatDriver_CatPttActive(void) { return cat_ptt; }
int Pmr171Tuner_Busy(void) { return tuner_busy; }
int Pmr171Tuner_CwHeld(void) { return cw_held; }
int Pmr171SwrSweep_CwHeld(void) { return sweep_cw; }
static int unpacks, damage;        /* the unpacker counted, and made to find a bad sum */
int __real_Pmr171FdvCb_Unpack(float *out);
int __wrap_Pmr171FdvCb_Unpack(float *out);
int __wrap_Pmr171FdvCb_Unpack(float *out) { unpacks++; return __real_Pmr171FdvCb_Unpack(out) && !damage; }

static float plain[FDV_CB_VALUES], unpacked[FDV_CB_VALUES];

/* ---- 2: the codec --------------------------------------------------------- */
#define FRAMES 60           /* 160 ms each */
static int16_t *speech;     /* voiced and unvoiced stretches, the pitch and the formants moving */
static size_t n_speech;
static void make_speech(size_t n)
{
    speech = malloc(n * sizeof *speech);
    n_speech = n;
    uint32_t r = 12345u;
    double ph = 0;
    for (size_t i = 0; i < n; i++) {
        const double t = i / 8000.0, f0 = 120 + 40 * sin(2.1 * t) + 15 * sin(9 * t);
        const double f1 = 500 + 250 * sin(3.3 * t), f2 = 1500 + 600 * sin(2.3 * t + 1);
        ph += 2 * M_PI * f0 / 8000;
        double x = 0;
        for (int h = 1; h * f0 < 3600; h++) {
            const double f = h * f0;
            x += sin(h * ph) * (exp(-pow((f - f1) / 150, 2)) + 0.5 * exp(-pow((f - f2) / 200, 2)) + 0.03);
        }
        r = r * 1664525u + 1013904223u;
        const double noise = (int32_t)r / 2147483648.0;
        const int kind = (int)(t * 2.5) % 4;
        speech[i] = (int16_t)(kind == 3 ? 40 * noise : kind == 2 ? 1500 * noise : 2500 * x + 60 * noise);
    }
}

/* one run in a process of its own: the codec's random phases for unvoiced speech (codec2_rand) run on from one
 * opening to the next, so only runs from the same start compare; the result is in shared memory */
struct out { size_t ntx, nrx; int synced, done; COMP tx[FRAMES * 1280]; int16_t rx[FRAMES * 1500]; };
static void codec_run(struct out *const p, const float *tables, int mode)
{
    Pmr171FdvCb_Set(NULL);
    struct freedv *f = freedv_open(mode);           /* no codebook is read to open it */
    if (!f) return;
    freedv_set_squelch_en(f, 0);
    if (tables) Pmr171FdvCb_Set(tables);
    const int ns = freedv_get_n_speech_samples(f), nm = freedv_get_n_nom_modem_samples(f), nx = freedv_get_n_max_modem_samples(f);
    const size_t frames = n_speech / (size_t)ns;
    for (size_t k = 0; k < frames && p->ntx + (size_t)nm <= sizeof p->tx / sizeof p->tx[0]; k++, p->ntx += (size_t)nm)
        freedv_comptx(f, p->tx + p->ntx, speech + k * (size_t)ns);
    int16_t in[nx], out[nx > ns ? nx : ns];
    for (size_t at = 0; at + (size_t)freedv_nin(f) <= p->ntx; ) {
        const int n = freedv_nin(f);
        for (int i = 0; i < n; i++) in[i] = (int16_t)p->tx[at + (size_t)i].real;
        at += (size_t)n;
        const int got = freedv_rx(f, out, in);
        if (freedv_get_sync(f) && p->nrx + (size_t)got <= sizeof p->rx / sizeof p->rx[0]) {
            p->synced++;
            memcpy(p->rx + p->nrx, out, (size_t)got * sizeof *out);
            p->nrx += (size_t)got;
        }
    }
    freedv_close(f);
    p->done = 1;
}
static struct out *codec(const float *tables, int mode)
{
    struct out *const p = mmap(NULL, sizeof *p, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) { perror("mmap"); exit(2); }
    fflush(stdout);
    const pid_t c = fork();
    if (c == 0) { codec_run(p, tables, mode); _exit(0); }
    int st = -1;
    CHECK(c > 0 && waitpid(c, &st, 0) == c && st == 0 && p->done);   /* a read of a missing book ends in a crash here */
    return p;
}
static int same(const struct out *a, const struct out *b)
{
    return a->ntx == b->ntx && a->nrx == b->nrx && memcmp(a->tx, b->tx, sizeof a->tx) == 0
        && memcmp(a->rx, b->rx, sizeof a->rx) == 0;
}

static void test_codec(void)
{
    make_speech(FRAMES * 1280u);
    struct out *const a = codec(plain, FREEDV_MODE_700D), *const b = codec(unpacked, FREEDV_MODE_700D);
    CHECK(a->synced > FRAMES / 2 && a->nrx > n_speech / 2);
    const int eq = same(a, b);
    CHECK(eq);
    static float other[FDV_CB_VALUES];              /* the comparison sees one value changed in each row */
    memcpy(other, plain, sizeof other);
    for (unsigned i = 0; i < FDV_CB_VALUES; i += 20) other[i] += 3.0f;
    struct out *const c = codec(other, FREEDV_MODE_700D);
    CHECK(!same(a, c));
    struct out *const d = codec(NULL, FREEDV_MODE_1600);   /* 1600 runs with no book at all */
    CHECK(d->synced > 0 && d->nrx > 0);
    printf("fdv700: 700D %zu modem samples sent, %zu speech samples received, %s from both\n", a->ntx, a->nrx, eq ? "the same" : "NOT the same");
}

/* ---- 3: the arena --------------------------------------------------------- */
static struct arena A;
static uint32_t gave_seen;
static void tick(void) { Pmr171Fdv700_Tick(&A); }
static int books_ok(void)
{
    return Pmr171Fdv_Ready() && Pmr171FdvCb_IsSet() && A.owner == ARENA_FREEDV
        && memcmp(newamp1vq_cb[0].cb, plain, sizeof plain) == 0 && newamp1vq_cb[1].cb == newamp1vq_cb[0].cb + FDV_CB_VALUES / 2;
}
static int shut(void) { return !Pmr171FdvCb_IsSet() && newamp1vq_cb[0].cb == NULL && A.owner != ARENA_FREEDV; }
static void mode(uint8_t dmod, uint8_t dig) { ts.dmod_mode = dmod; ts.digital_mode = dig; }
static int why_is(const char *w) { const char *y = Pmr171Fdv700_Why(); return w ? y && strcmp(w, y) == 0 : y == NULL; }

static void test_arena(void *mem, size_t bytes)
{
    CHECK(arena_init(&A, mem, bytes) == ARENA_OK);
    memset(&ts, 0, sizeof ts);
    f_FREEDV = (struct freedv *)&A;                 /* open: never followed here */
    gave_seen = Pmr171Fdv700_Gave();

    /* 1600 takes nothing in any mode; 700D picked elsewhere takes nothing either */
    for (int sub = 0; sub < 2; sub++)
        for (uint8_t d = DEMOD_USB; d <= DEMOD_DIGI; d++)
            for (uint8_t g = DigitalMode_None; g <= DigitalMode_BPSK; g++) {
                if (sub && d == DEMOD_DIGI && g == DigitalMode_FreeDV) continue;
                freedv_conf.mode = (uint8_t)sub; mode(d, g); tick();
                CHECK(shut() && A.owner == ARENA_FREE && why_is(NULL) && Pmr171Fdv_Ready() == !sub);
            }

    /* 700D on, by any way in; kept; off, by any way out */
    static const struct { uint8_t dmod, dig, sub; } out_by[] = {
        { DEMOD_USB, DigitalMode_FreeDV, 1 },       /* a mode key, a band, a channel, CAT: the codec's name may stay */
        { DEMOD_DIGI, DigitalMode_None, 1 }, { DEMOD_DIGI, DigitalMode_RTTY, 1 }, { DEMOD_DIGI, DigitalMode_FreeDV, 0 } };
    for (unsigned i = 0; i < sizeof out_by / sizeof out_by[0]; i++) {
        freedv_conf.mode = 1; mode(DEMOD_DIGI, DigitalMode_FreeDV);
        CHECK(!Pmr171Fdv_Ready());                  /* before the first pass: neither decoded nor sent */
        tick(); CHECK(books_ok() && why_is(NULL));
        const float *const at = newamp1vq_cb[0].cb;
        tick(); tick(); CHECK(books_ok() && newamp1vq_cb[0].cb == at);
        CHECK(arena_claim(&A, ARENA_FT8) == ARENA_BUSY);   /* FT8 or a decoder over it: refused */
        const uint32_t g = Pmr171Fdv700_Gave();
        freedv_conf.mode = out_by[i].sub; mode(out_by[i].dmod, out_by[i].dig); tick();
        CHECK(shut() && A.owner == ARENA_FREE && Pmr171Fdv700_Gave() == g + 1u);
        CHECK(arena_claim(&A, ARENA_FT8) == ARENA_OK && arena_release(&A, ARENA_FT8) == ARENA_OK);   /* the same pass */
    }

    /* another holds it: shut, said, tried again by itself */
    static const struct { uint8_t owner; const char *why; } by[] = { { ARENA_FT8, "FT8 is on" }, { ARENA_FT4, "FT4 is on" },
        { ARENA_WSPR, "WSPR is on" }, { ARENA_SSTV, "SSTV is on" }, { ARENA_JS8, "JS8 is on" }, { ARENA_WEFAX, "WeFax is on" },
        { ARENA_OLIVIA, "Olivia is on" }, { ARENA_FT2, "FT2 is on" } };
    CHECK(sizeof by / sizeof by[0] == ARENA_OWNERS - 2);   /* a new owner needs its words */
    for (unsigned i = 0; i < sizeof by / sizeof by[0]; i++) {
        mode(DEMOD_USB, DigitalMode_None); freedv_conf.mode = 1; tick();
        CHECK(arena_claim(&A, by[i].owner) == ARENA_OK);
        uint8_t *const theirs = arena_take(&A, by[i].owner, 1000u, 8u);
        memset(theirs, 0x5A, 1000u);
        mode(DEMOD_DIGI, DigitalMode_FreeDV); tick(); tick();
        CHECK(shut() && !Pmr171Fdv_Ready() && why_is(by[i].why) && A.owner == by[i].owner);
        int kept = 1; for (int k = 0; k < 1000; k++) kept &= theirs[k] == 0x5A;
        CHECK(kept);
        char line[40];                              /* fdv_status's */
        CHECK(snprintf(line, sizeof line, "%s can't open: %s", "700D", Pmr171Fdv700_Why()) < (int)sizeof line);
        const char *const tx = Pmr171Fdv700_TxText();                       /* the key-up's: the whole of it fits */
        CHECK(snprintf(line, sizeof line, "TX off: turn %s", by[i].why) > 0 && tx && strlen(tx) <= 32u && strstr(tx, " off for 700D")
              && strncmp(tx, line, strlen(line) - strlen(" is on")) == 0);
        if (i & 1) { mode(DEMOD_USB, DigitalMode_None); tick(); CHECK(why_is(NULL) && Pmr171Fdv700_Gave()); arena_release(&A, by[i].owner); continue; }
        CHECK(arena_release(&A, by[i].owner) == ARENA_OK); tick(); CHECK(books_ok() && why_is(NULL));
    }
    mode(DEMOD_USB, DigitalMode_None); tick(); CHECK(shut());

    /* keyed in any way: not opened, not given back; done on the first pass after */
    for (int k = 0; k < 8; k++) {
        #define KEY(v) do { switch (k) { case 0: ts.txrx_mode = (v) ? TRX_MODE_TX : TRX_MODE_RX; break; case 1: ts.ptt_req = (v); break; \
            case 2: ts.tx_stop_req = (v); break; case 3: ts.tune = (v); break; case 4: cat_ptt = (v); break; \
            case 5: tuner_busy = (v); break; case 6: cw_held = (v); break; default: sweep_cw = (v); } } while (0)
        KEY(1); mode(DEMOD_DIGI, DigitalMode_FreeDV); tick(); CHECK(shut() && !Pmr171Fdv_Ready());
        KEY(0); tick(); CHECK(books_ok());
        const uint32_t g = Pmr171Fdv700_Gave();
        KEY(1); tick(); CHECK(books_ok());
        mode(DEMOD_CW, DigitalMode_FreeDV); tick(); CHECK(books_ok());       /* a tune's CW carrier over a send */
        mode(DEMOD_DIGI, DigitalMode_FreeDV); tick(); CHECK(books_ok() && Pmr171Fdv700_Gave() == g);
        mode(DEMOD_USB, DigitalMode_None); tick(); CHECK(books_ok());
        KEY(0); tick(); CHECK(shut() && A.owner == ARENA_FREE);
    }
    f_FREEDV = NULL; freedv_conf.mode = 0; CHECK(!Pmr171Fdv_Ready());        /* no modem: nothing runs, 1600 too */
    CHECK(A.faults == 0 && arena_claim(&A, ARENA_FT8) == ARENA_OK && A.faults == 0 && arena_release(&A, ARENA_FT8) == ARENA_OK);
}

/* ---- 4: FreeDv_HandleFreeDv over counted stubs ---------------------------- */
static int n_tx, n_rx, n_clear, avail;
typedef struct { float real, imag; } fdv_iq_rb_item_t;
typedef int16_t fdv_demod_rb_item_t;
static int fdv_audio_rb, fdv_iq_rb, fdv_demod_rb;
#define RingBuffer_GetData(b) ((void)(b), avail)
#define RingBuffer_GetRoom(b) ((void)(b), 10000)
#define RingBuffer_ClearGetTail(b) ((void)(b), n_clear++)
#define RingBuffer_ClearPutHead(b) ((void)(b), n_clear++)
#define RingBuffer_GetSamples(b, s, n) ((void)(b), memset((s), 0, (size_t)(n) * 2u), avail = 0)
#define RingBuffer_PutSamples(b, s, n) ((void)(b), (void)(s), (void)(n))
#define profileTimedEventStart(n) ((void)0)
#define profileTimedEventStop(n) ((void)0)
#define freedv_get_n_speech_samples(f) (1280)
#define freedv_get_n_nom_modem_samples(f) (1280)
#define freedv_get_n_max_modem_samples(f) (1300)
#define freedv_nin(f) (1280)
#define freedv_comptx(f, o, i) ((void)(f), memset((o), 0, sizeof *(o)), (void)(i), n_tx++)
#define freedv_rx(f, o, i) ((void)(f), (void)(o), (void)(i), n_rx++, 0)
#define freedv_get_sync(f) (0)
#define freedv_set_total_bit_errors(f, v) ((void)0)
#define freedv_set_total_bits(f, v) ((void)0)
void FreeDv_HandleFreeDv(void);
#include HANDLE_FN

static void test_handle(void)
{
    static uint8_t mem[256 * 1024] __attribute__((aligned(32)));
    CHECK(arena_init(&A, mem, sizeof mem) == ARENA_OK);
    memset(&ts, 0, sizeof ts);
    f_FREEDV = (struct freedv *)&A; freedv_conf.mode = 1; mode(DEMOD_DIGI, DigitalMode_FreeDV);
    for (int tx = 0; tx < 2; tx++) {
        ts.txrx_mode = tx ? TRX_MODE_TX : TRX_MODE_RX;
        n_tx = n_rx = 0; avail = 5000; FreeDv_HandleFreeDv(); FreeDv_HandleFreeDv();
        CHECK(n_tx == 0 && n_rx == 0);              /* no books: neither decoded nor sent */
    }
    ts.txrx_mode = TRX_MODE_RX; tick(); CHECK(books_ok());
    n_clear = 0; avail = 5000; FreeDv_HandleFreeDv();
    CHECK(n_clear == 2 && n_rx == 1);               /* what waited while shut is dropped first */
    ts.txrx_mode = TRX_MODE_TX; avail = 5000; n_clear = 0; FreeDv_HandleFreeDv();
    CHECK(n_tx == 1 && n_clear == 2);
    ts.txrx_mode = TRX_MODE_RX; freedv_conf.mode = 0; n_rx = 0; avail = 5000; FreeDv_HandleFreeDv();
    CHECK(n_rx == 1);                               /* 1600 the same pass, no books asked */
    tick(); CHECK(shut()); avail = 5000; FreeDv_HandleFreeDv(); CHECK(n_rx == 2);
}

/* ---- 5: a bad table sum: said, never sent, and not tried again on each pass. Last: it lasts until a restart */
static void test_damaged(void)
{
    static uint8_t mem[256 * 1024] __attribute__((aligned(32)));
    CHECK(arena_init(&A, mem, sizeof mem) == ARENA_OK);
    memset(&ts, 0, sizeof ts);
    f_FREEDV = (struct freedv *)&A; freedv_conf.mode = 1; mode(DEMOD_DIGI, DigitalMode_FreeDV);
    damage = 1; unpacks = 0;
    for (int i = 0; i < 5; i++) { tick(); CHECK(shut() && !Pmr171Fdv_Ready() && why_is("bad tables") && A.owner == ARENA_FREE); }
    CHECK(unpacks == 1 && Pmr171Fdv700_TxText() == NULL);      /* no mode to turn off */
    mode(DEMOD_USB, DigitalMode_None); tick(); CHECK(why_is(NULL));
    mode(DEMOD_DIGI, DigitalMode_FreeDV); tick(); tick(); CHECK(unpacks == 1 && shut() && why_is("bad tables"));
    freedv_conf.mode = 0; tick(); CHECK(Pmr171Fdv_Ready() && why_is(NULL));   /* 1600 runs */
}

int main(void)
{
    CHECK(sizeof codes0 == FDV_CB_BYTES / 2 && sizeof codes1 == FDV_CB_BYTES / 2);
    memcpy(plain, codes0, sizeof codes0);
    memcpy(plain + FDV_CB_VALUES / 2, codes1, sizeof codes1);
    memset(unpacked, 0xA5, sizeof unpacked);
    CHECK(Pmr171FdvCb_Unpack(unpacked) == 1);
    unsigned bad = 0;
    for (unsigned i = 0; i < FDV_CB_VALUES; i++) bad += memcmp(&plain[i], &unpacked[i], 4) != 0;
    CHECK(bad == 0);
    for (int b = 0; b < 2; b++)
        CHECK(newamp1vq_cb[b].k == plain_cb[b].k && newamp1vq_cb[b].log2m == plain_cb[b].log2m && newamp1vq_cb[b].m == plain_cb[b].m);
    printf("fdv700: %u values, %u differ\n", FDV_CB_VALUES, bad);
    test_codec();
    static uint8_t mem[256 * 1024] __attribute__((aligned(32)));
    test_arena(mem, sizeof mem);
    void *const radio = mmap((void *)0x30008000u, sizeof mem, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);   /* the arena's own address */
    CHECK(radio == (void *)0x30008000u);
    if (radio == (void *)0x30008000u) {
        test_arena(radio, sizeof mem);
        f_FREEDV = (struct freedv *)&A; freedv_conf.mode = 1; mode(DEMOD_DIGI, DigitalMode_FreeDV); tick();
        CHECK(books_ok() && newamp1vq_cb[0].cb == (const float *)0x30020000u);   /* SRAM2: cached (main.c's MPU_Config) */
        mode(DEMOD_USB, DigitalMode_None); tick(); CHECK(shut());
        munmap(radio, sizeof mem);
    }
    test_handle();
    test_damaged();
    printf("fdv700: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
