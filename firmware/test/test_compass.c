/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for compass/: the probe, the stock's set-ups and reads on a fake bus
 * whose register values are set by hand (no recording from the radio exists yet). */
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "compass.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct {
    uint8_t present[128];
    uint8_t reg[128][256];
    int busy_left;                 /* calls answered CMP_BUSY before any other */
    int log_n;
    uint8_t log[64][3];            /* writes: address, register, value */
    int bad_addr;                  /* a call to an address outside the four */
} fake_t;

static int allowed(uint8_t a) { return a == 0x68 || a == 0x0C || a == 0x19 || a == 0x1E; }

static int f_wr(void *ctx, uint8_t a, const uint8_t *d, size_t n)
{
    fake_t *f = ctx;
    if (!allowed(a)) f->bad_addr = 1;
    if (f->busy_left > 0) { f->busy_left--; return CMP_BUSY; }
    if (!f->present[a]) return CMP_NACK;
    if (n == 2 && f->log_n < 64) {
        f->log[f->log_n][0] = a; f->log[f->log_n][1] = d[0]; f->log[f->log_n][2] = d[1];
        f->log_n++;
        f->reg[a][d[0]] = d[1];
    }
    return CMP_OK;
}

static int f_rd(void *ctx, uint8_t a, uint8_t r, uint8_t *d, size_t n)
{
    fake_t *f = ctx;
    if (!allowed(a)) f->bad_addr = 1;
    if (f->busy_left > 0) { f->busy_left--; return CMP_BUSY; }
    if (!f->present[a]) return CMP_NACK;
    if (a == 0x19) r &= 0x7F;      /* the accelerometer's address step bit */
    for (size_t i = 0; i < n; i++) d[i] = f->reg[a][(uint8_t)(r + i)];
    return CMP_OK;
}

static fake_t F;
static cmp_bus_t B = { f_wr, f_rd, &F };
static cmp_t C;

static void put_be(uint8_t a, uint8_t r, int16_t v) { F.reg[a][r] = (uint8_t)((uint16_t)v >> 8); F.reg[a][r + 1] = (uint8_t)v; }
static void put_le(uint8_t a, uint8_t r, int16_t v) { F.reg[a][r] = (uint8_t)v; F.reg[a][r + 1] = (uint8_t)((uint16_t)v >> 8); }

static void start(void) { memset(&F, 0, sizeof F); cmp_init(&C, &B); }

/* ticks every 10 ms until ready or failed, at most 1 s */
static uint32_t run_setup(uint32_t t)
{
    for (int i = 0; i < 100 && C.probe.state != CMP_S_READY && C.probe.state != CMP_S_FAILED; i++, t += 10)
        cmp_tick(&C, t);
    return t;
}

/* the writes the stock's set-up makes, from the report's trace */
static const uint8_t want_9250[][3] = {
    {0x68,0x6B,0x80},{0x68,0x6B,0x00},{0x68,0x1B,0x1B},{0x68,0x1C,0x00},{0x68,0x19,0x13},{0x68,0x1A,0x04},
    {0x68,0x38,0x00},{0x68,0x6A,0x00},{0x68,0x23,0x00},{0x68,0x37,0x82},{0x68,0x6B,0x01},{0x68,0x6C,0x00},
    {0x68,0x19,0x13},{0x68,0x1A,0x04},{0x0C,0x0B,0x01},{0x0C,0x0A,0x01} };
static const uint8_t want_303[][3] = { {0x19,0x20,0x37},{0x19,0x23,0x00},{0x1E,0x01,0xA0},{0x1E,0x02,0x00} };
static const uint8_t want_6050[][3] = { {0x68,0x6B,0x00},{0x68,0x19,0x07},{0x68,0x1C,0x00},{0x68,0x1B,0x00} };

static int log_is(const uint8_t (*w)[3], int n)
{
    if (F.log_n != n) { printf("  %d writes, want %d\n", F.log_n, n); return 0; }
    return memcmp(F.log, w, (size_t)n * 3) == 0;
}

static void test_none(void)
{
    start();
    CHECK(cmp_tick(&C, 0) == CMP_S_ABSENT);
    CHECK(C.probe.magic == CMP_PROBE_MAGIC && C.probe.done == 1 && C.probe.type == CMP_NONE);
    CHECK(!C.probe.who1_ok && !C.probe.acc_ack && !C.probe.who2_ok && !C.probe.acc_id_ok && !C.probe.mag_id_ok);
    CHECK(F.log_n == 0);           /* the probe writes nothing */
    cmp_out_t o;
    CHECK(cmp_read(&C, 1000, &o) == 0 && !o.heading && !o.attitude);
}

static void test_mpu9250(void)
{
    start();
    F.present[0x68] = F.present[0x0C] = 1;
    F.reg[0x68][0x75] = 0x71;
    F.reg[0x0C][0x00] = 0x48;
    CHECK(cmp_tick(&C, 0) == CMP_S_SETUP && C.probe.type == CMP_MPU9250 && C.probe.who1 == 0x71 && C.probe.who1_ok);
    CHECK(F.log_n == 0);
    cmp_tick(&C, 0);               /* the reset */
    cmp_tick(&C, 50);              /* still in its 100 ms */
    CHECK(F.log_n == 1);
    run_setup(100);
    CHECK(C.probe.state == CMP_S_READY && C.probe.err == 0 && C.probe.ak_wia == 0x48);
    CHECK(log_is(want_9250, 16));
    /* flat, x to the east: up (0, 0, 1 g); the field north and down, in the AK8963's axes x north, z down */
    put_be(0x68, 0x3B, 0); put_be(0x68, 0x3D, 0); put_be(0x68, 0x3F, 16384);
    F.reg[0x0C][0x02] = 1;
    put_le(0x0C, 0x03, 200); put_le(0x0C, 0x05, 0); put_le(0x0C, 0x07, 400); F.reg[0x0C][0x09] = 0x10;
    F.log_n = 0;
    cmp_out_t o;
    CHECK(cmp_read(&C, 2000, &o) == 1 && o.heading && o.attitude);
    CHECK(o.heading_dd == 900 && o.pitch_dd == 0 && o.roll_dd == 0);
    CHECK(F.log_n == 1 && F.log[0][0] == 0x0C && F.log[0][1] == 0x0A && F.log[0][2] == 0x01);  /* the next measurement */
    /* an overflowed sample is dropped: the heading stays */
    F.reg[0x0C][0x09] = 0x08; put_le(0x0C, 0x03, -200);
    CHECK(cmp_read(&C, 2300, &o) == 1 && o.heading_dd == 900);
    /* not ready: the last sample is used */
    F.reg[0x0C][0x02] = 0;
    CHECK(cmp_read(&C, 2600, &o) == 1 && o.heading_dd == 900);
    /* reads closer than CMP_READ_MS give the last answer without the bus */
    F.present[0x68] = 0;
    CHECK(cmp_read(&C, 2700, &o) == 1 && C.probe.reads_bad == 0);
    /* every read failing: no answer after 3 s */
    CHECK(cmp_read(&C, 2900, &o) == 1 && C.probe.reads_bad == 1);
    CHECK(cmp_read(&C, 5700, &o) == 0 && !o.heading);
}

static void test_lsm303(void)
{
    start();
    F.present[0x19] = F.present[0x1E] = 1;
    memcpy(&F.reg[0x1E][0x0A], "H43", 3);
    CHECK(cmp_tick(&C, 0) == CMP_S_SETUP && C.probe.type == CMP_LSM303 && C.probe.acc_ack && !C.probe.who1_ok);
    CHECK(C.probe.mag_id_ok && !memcmp(C.probe.mag_id, "H43", 3));
    run_setup(0);
    CHECK(C.probe.state == CMP_S_READY && log_is(want_303, 4));
    /* flat, x to the south: the field along -x and down; the magnetometer sends X, Z, Y */
    put_le(0x19, 0x28, 0); put_le(0x19, 0x2A, 0); put_le(0x19, 0x2C, 16384);
    put_be(0x1E, 0x03, -450); put_be(0x1E, 0x05, -400); put_be(0x1E, 0x07, 0);
    cmp_out_t o;
    CHECK(cmp_read(&C, 1000, &o) == 1 && o.heading && o.heading_dd == 1800 && o.pitch_dd == 0);
    /* x to the west, nose up 30 degrees: built by cmp_solve's own test below; here the axes order only */
    put_be(0x1E, 0x03, 0); put_be(0x1E, 0x05, -400); put_be(0x1E, 0x07, -450);
    CHECK(cmp_read(&C, 1300, &o) == 1 && o.heading_dd == 2700);
    put_be(0x1E, 0x03, -4096);     /* overflow: no new answer */
    CHECK(cmp_read(&C, 1600, &o) == 1 && o.heading_dd == 2700 && C.probe.reads_bad == 1);
}

static void test_mpu6050(void)
{
    start();
    F.present[0x68] = 1;
    F.reg[0x68][0x75] = 0x68;
    CHECK(cmp_tick(&C, 0) == CMP_S_SETUP && C.probe.type == CMP_MPU6050 && C.probe.who2 == 0x68 && C.probe.who2_ok);
    run_setup(0);
    CHECK(C.probe.state == CMP_S_READY && log_is(want_6050, 4));
    put_be(0x68, 0x3B, 8192); put_be(0x68, 0x3D, 0); put_be(0x68, 0x3F, 14189);   /* nose up 30 degrees */
    cmp_out_t o;
    CHECK(cmp_read(&C, 1000, &o) == 1 && o.attitude && !o.heading && o.pitch_dd == 300 && o.roll_dd == 0);
}

static void test_busy_and_fail(void)
{
    start();
    F.present[0x68] = 1; F.reg[0x68][0x75] = 0x73;   /* an MPU-9255 id; no AK8963 answers */
    F.busy_left = 3;
    CHECK(cmp_tick(&C, 0) == CMP_S_PROBE && C.probe.busy == 1 && !C.probe.done);
    cmp_tick(&C, 0); cmp_tick(&C, 0);
    CHECK(cmp_tick(&C, 0) == CMP_S_SETUP && C.probe.type == CMP_MPU9250 && C.probe.busy == 3);
    run_setup(0);
    CHECK(C.probe.state == CMP_S_FAILED && C.probe.err == 16);   /* the WIA check */
    cmp_out_t o;
    CHECK(cmp_read(&C, 2000, &o) == 0);
    /* a bus held for good: the probe gives up */
    start();
    F.busy_left = 1000;
    for (int i = 0; i < 300; i++) cmp_tick(&C, 0);
    CHECK(C.probe.state == CMP_S_FAILED && C.probe.done && C.probe.busy == CMP_BUSY_MAX);
    CHECK(!F.bad_addr);
}

/* heading, pitch and roll back from samples built from the sensor's axes in the
 * world (east, north, up); the field 0.2 north, 0.45 down */
static void test_solve(void)
{
    const float d2r = 3.14159265f / 180.0f;
    int worst = 0;
    for (int h = 0; h < 360; h += 10)
        for (int pi = 0; pi < 3; pi++)
            for (int ri = 0; ri < 3; ri++) {
                const float p = (float)(pi == 0 ? -40 : pi == 1 ? 0 : 25) * d2r, r = (float)(ri == 0 ? -30 : ri == 1 ? 0 : 45) * d2r;
                const float x[3] = { sinf(h * d2r) * cosf(p), cosf(h * d2r) * cosf(p), sinf(p) };
                const float lb[3] = { -cosf(h * d2r), sinf(h * d2r), 0 };
                const float ub[3] = { x[1] * lb[2] - x[2] * lb[1], x[2] * lb[0] - x[0] * lb[2], x[0] * lb[1] - x[1] * lb[0] };
                float y[3], z[3];
                for (int i = 0; i < 3; i++) y[i] = lb[i] * cosf(r) + ub[i] * sinf(r);
                z[0] = x[1] * y[2] - x[2] * y[1]; z[1] = x[2] * y[0] - x[0] * y[2]; z[2] = x[0] * y[1] - x[1] * y[0];
                const float up[3] = { 0, 0, 1 }, bf[3] = { 0, 0.2f, -0.45f };
                float acc[3], mag[3];
                const float *ax[3] = { x, y, z };
                for (int i = 0; i < 3; i++) {
                    acc[i] = up[0] * ax[i][0] + up[1] * ax[i][1] + up[2] * ax[i][2];
                    mag[i] = bf[0] * ax[i][0] + bf[1] * ax[i][1] + bf[2] * ax[i][2];
                }
                cmp_out_t o;
                cmp_solve(acc, mag, &o);
                int dh = (int)o.heading_dd - h * 10;
                if (dh > 1800) dh -= 3600;
                if (dh < -1800) dh += 3600;
                const int dp = o.pitch_dd - (int)lroundf(p / d2r * 10), dr = o.roll_dd - (int)lroundf(r / d2r * 10);
                const int e = abs(dh) > abs(dp) ? (abs(dh) > abs(dr) ? abs(dh) : abs(dr)) : (abs(dp) > abs(dr) ? abs(dp) : abs(dr));
                if (e > worst) worst = e;
                CHECK(o.heading && o.attitude && o.heading_dd < 3600);
            }
    CHECK(worst <= 5);             /* half a degree */
    printf("solve: worst error %d tenths of a degree\n", worst);
    const float z0[3] = { 0, 0, 0 }, m[3] = { 1, 0, 0 };
    cmp_out_t o;
    cmp_solve(z0, m, &o);
    CHECK(!o.heading && !o.attitude);   /* free fall: nothing */
}

int main(void)
{
    test_none();
    test_mpu9250();
    test_lsm303();
    test_mpu6050();
    test_busy_and_fail();
    test_solve();
    printf("test_compass: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
