/* SPDX-License-Identifier: GPL-3.0-or-later
 * catsim: firmware/cat on a pseudo-terminal, with a stub radio, for host
 * tests with rigctl and other CAT programs.  PTT goes through the real
 * firmware/txpolicy check (with catsim_bound.c's stub bound).
 *
 *   catsim SECONDS     prints "PTY /dev/pts/N" on stdout, logs each event
 *                      on stderr, and exits after SECONDS (or on SIGTERM).
 *   catsim SECONDS stock   acts as a stock radio where ours differs: 0xF0
 *                      is echoed, and 0x0B d21 bit 6 (the tuner) stays 0.
 */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <stdarg.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "cat_dispatch.h"
#include "cat_status.h"
#include "txpolicy.h"

static struct {
    uint32_t fa, fb;
    uint8_t  ma, mb;
    bool     vfo_b, split, tx, tuner;
    uint8_t  s_meter;
    uint8_t  po_bar, swr4;      /* 0x0B d22 in TX, d23: the stub's meters */
    txp_settings_t txp;
} r;
static int master = -1;
static volatile sig_atomic_t stop;

static void on_term(int sig) { (void)sig; stop = 1; }
/* SIGUSR1: the stub's S-meter to count 18, what the radio sent on 7.130 MHz on
   21 Dec (S9 on UHSDR's table); SIGUSR2: back to its count of 5 */
static volatile sig_atomic_t s_high;
static void on_usr(int sig) { s_high = sig == SIGUSR1; }

static void ev(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void ev(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "  [A %u m%u, B %u m%u, %s, split %d, tx %d]\n",
            (unsigned)r.fa, r.ma, (unsigned)r.fb, r.mb, r.vfo_b ? "VFO B" : "VFO A",
            r.split, r.tx);
}

static txp_mode_t txp_mode(uint8_t m)
{
    switch (m) {
    case CAT_M_LSB:                return TXP_MODE_LSB;
    case CAT_M_USB:                return TXP_MODE_USB;
    case CAT_M_CWR: case CAT_M_CWL: return TXP_MODE_CW;
    case CAT_M_AM:                 return TXP_MODE_AM;
    case CAT_M_DIGI: case CAT_M_PKT: return TXP_MODE_DIGI;
    default:                       return TXP_MODE_FM;  /* WFM, NFM, DMR */
    }
}

static void op_freq(uint32_t a, uint32_t b) { r.fa = a; r.fb = b; ev("FREQ %u %u", (unsigned)a, (unsigned)b); }
static void op_mode(uint8_t a, uint8_t b)
{
    /* the stub keeps the old mode for a value outside enum cat_mode */
    if (a <= CAT_M_DMR) r.ma = a;
    if (b <= CAT_M_DMR) r.mb = b;
    ev("MODE %u %u", a, b);
}
static void op_vfo(bool b)   { r.vfo_b = b; ev("VFO %d", b); }
static void op_split(bool on) { r.split = on; ev("SPLIT %d", on); }
static void op_ptt(bool tx)
{
    if (!tx) { r.tx = false; ev("PTT 0"); return; }
    bool b = r.split ? !r.vfo_b : r.vfo_b;          /* the VFO that transmits */
    uint32_t f = b ? r.fb : r.fa;
    txp_result_t res = txp_check(&r.txp, f, txp_mode(b ? r.mb : r.ma));
    r.tx = res == TXP_OK;
    ev("PTT 1 %s %u: %s", r.tx ? "keyed" : "refused", (unsigned)f, txp_reason(res));
}
static bool op_in_tx(void) { return r.tx; }
static void op_power_off(void) { ev("POWER_OFF"); }
/* level commands (0x28 power, 0x21 the TUNE key, ...): the value the dispatcher passes */
static bool stock;
static void op_level(uint8_t cmd, int32_t v)
{
    if (cmd == CAT_ATU)                 /* a short TUNE press: toggles, either value */
        r.tuner = !r.tuner;
    ev("LEVEL %02X %d", cmd, (int)v);
}
static uint8_t op_status(uint8_t out[27])
{
    cat_status_t s;
    memset(&s, 0, sizeof s);
    s.tx = r.tx; s.mode_a = r.ma; s.mode_b = r.mb; s.freq_a = r.fa; s.freq_b = r.fb;
    s.vfo_b = r.vfo_b;                  /* d11: the VFO, 0 A, 1 B, as the stock */
    s.voltage_mv = 12000; s.s_or_po = r.tx ? r.po_bar : s_high ? 18 : r.s_meter; s.meter_is_po = r.tx;
    s.saa_type = 0; s.saa = r.swr4;     /* d23: SWR x 4, the last TX value */
    s.tuner_on = r.tuner && !stock;     /* d21 bit 6: ours; the stock leaves it 0 */
    return cat_status_encode(&s, out);
}

static void op_send(enum cat_iface i, const uint8_t *f, size_t n)
{
    (void)i;
    uint8_t e[CAT_MIN_FRAME];
    if (stock && n > 5 && f[0] == CAT_SYNC0 && f[5] == CAT_IDENTIFY) {
        n = cat_frame_build(e, CAT_IDENTIFY, NULL, 0);   /* the stock: no 0xF0, */
        f = e;                                           /* the frame echoed    */
    }
    if (n > 5) ev("TX cmd %02X, %u bytes", f[5], (unsigned)n);
    while (n) {
        ssize_t w = write(master, f, n);
        if (w < 0) { if (errno == EINTR || errno == EAGAIN) continue; return; }
        f += w; n -= (size_t)w;
    }
}

int main(int argc, char **argv)
{
    int secs = argc > 1 ? atoi(argv[1]) : 60;
    if (secs <= 0 || secs > 3600) { fprintf(stderr, "usage: catsim SECONDS (1-3600) [stock]\n"); return 2; }
    stock = argc > 2 && !strcmp(argv[2], "stock");
    int slave;
    char name[128];
    struct termios t;
    if (openpty(&master, &slave, name, NULL, NULL) < 0) { perror("openpty"); return 1; }
    tcgetattr(slave, &t);
    cfmakeraw(&t);
    cfsetspeed(&t, B115200);
    tcsetattr(slave, TCSANOW, &t);          /* the slave stays open: no hangup
                                               between rigctl runs */
    signal(SIGTERM, on_term); signal(SIGINT, on_term); signal(SIGPIPE, SIG_IGN);
    signal(SIGUSR1, on_usr); signal(SIGUSR2, on_usr);

    r.fa = r.fb = 14074000u; r.ma = r.mb = CAT_M_USB; r.s_meter = 5;
    r.po_bar = 32; r.swr4 = 6;          /* 2 W in power range 0 (W x 16), SWR 1.5 */
    txp_settings_default(&r.txp);
    r.txp.tx_lock = false; r.txp.tx_range = TXP_RANGE_FILTERS;   /* the shipped default */

    static struct cat_radio_ops ops;
    ops.set_freq = op_freq; ops.set_mode = op_mode; ops.set_ptt = op_ptt;
    ops.select_vfo = op_vfo; ops.set_split = op_split; ops.fill_status = op_status;
    ops.in_tx = op_in_tx; ops.power_off = op_power_off; ops.set_level = op_level;
    static struct cat_ctx c;
    cat_ctx_init(&c, &ops, op_send);

    printf("PTY %s\n", name);
    fflush(stdout);
    ev(stock ? "START stock" : "START");
    time_t end = time(NULL) + secs;
    uint8_t buf[512];
    while (!stop && time(NULL) < end) {
        /* Hamlib since 4b39d3cd6 (master, Sep 2026) sets TIOCEXCL on the port;
           the flag outlives rigctl while this slave stays open, so the next
           rigctl's open fails with EBUSY. Clear it every pass (100 ms at most;
           Hamlib retries its open every 500 ms). */
        ioctl(slave, TIOCNXCL);
        struct pollfd p = { .fd = master, .events = POLLIN };
        int k = poll(&p, 1, 100);
        if (k <= 0) continue;
        ssize_t n = read(master, buf, sizeof buf);
        if (n <= 0) continue;
        for (ssize_t i = 0; i < n; i++)
            if (buf[i] == 0xA5 && i + 5 < n && buf[i + 1] == 0xA5 && buf[i + 2] == 0xA5
                && buf[i + 3] == 0xA5)
                fprintf(stderr, "RX cmd %02X len %u\n", buf[i + 5], buf[i + 4]);
        cat_rx(&c, CAT_IF_USB, buf, (size_t)n);
    }
    ev("END");
    return 0;
}
