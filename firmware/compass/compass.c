/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the compass and motion sensor (compass.h). */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "compass.h"
#include "bank2.h"   /* BANK2_CODE: this module is the first code in bank 2 (main loop only) */

_Static_assert(sizeof(cmp_probe_t) == 24, "the probe's SWD layout");
_Static_assert(offsetof(cmp_probe_t, type) == 5 && offsetof(cmp_probe_t, acc_ack) == 8
               && offsetof(cmp_probe_t, mag_id) == 13 && offsetof(cmp_probe_t, state) == 18
               && offsetof(cmp_probe_t, ak_wia) == 20 && offsetof(cmp_t, probe) == 0, "the probe's SWD layout");

#define CMP_STALE_MS 3000u   /* an answer older than this is no answer */

/* A set-up step: a register write, or a read that must give one of three values. */
enum { OP_W, OP_C };
typedef struct { uint8_t op, a7, reg, v0, v1, v2, wait_ms; } step_t;

/* The stock's set-ups, register for register (report: 0x08065668, 0x0805F920, 0x08065128). */
static const step_t set_mpu9250[] = {
    { OP_W, CMP_A_MPU, 0x6B, 0x80, 0, 0, 100 },  /* PWR_MGMT_1: reset, then 100 ms */
    { OP_W, CMP_A_MPU, 0x6B, 0x00, 0, 0, 0 },
    { OP_W, CMP_A_MPU, 0x1B, 0x1B, 0, 0, 0 },    /* GYRO_CONFIG: (3 << 3 | 3) & 0xFB, +-2000 dps */
    { OP_W, CMP_A_MPU, 0x1C, 0x00, 0, 0, 0 },    /* ACCEL_CONFIG: +-2 g */
    { OP_W, CMP_A_MPU, 0x19, 19,   0, 0, 0 },    /* SMPLRT_DIV: 1000 / 50 - 1 */
    { OP_W, CMP_A_MPU, 0x1A, 0x04, 0, 0, 0 },    /* CONFIG: low-pass for 25 Hz */
    { OP_W, CMP_A_MPU, 0x38, 0x00, 0, 0, 0 },    /* INT_ENABLE off */
    { OP_W, CMP_A_MPU, 0x6A, 0x00, 0, 0, 0 },    /* USER_CTRL: I2C master off */
    { OP_W, CMP_A_MPU, 0x23, 0x00, 0, 0, 0 },    /* FIFO_EN off */
    { OP_W, CMP_A_MPU, 0x37, 0x82, 0, 0, 0 },    /* INT_PIN_CFG: active low, I2C bypass on */
    { OP_C, CMP_A_MPU, 0x75, 0x71, 0x73, 0x73, 0 },
    { OP_W, CMP_A_MPU, 0x6B, 0x01, 0, 0, 0 },    /* clock from the gyro's PLL */
    { OP_W, CMP_A_MPU, 0x6C, 0x00, 0, 0, 0 },    /* PWR_MGMT_2: every axis on */
    { OP_W, CMP_A_MPU, 0x19, 19,   0, 0, 0 },
    { OP_W, CMP_A_MPU, 0x1A, 0x04, 0, 0, 0 },
    { OP_C, CMP_A_AK,  0x00, 0x48, 0x48, 0x48, 0 },  /* AK8963 WIA */
    { OP_W, CMP_A_AK,  0x0B, 0x01, 0, 0, 50 },   /* CNTL2: soft reset, then 50 ms */
    { OP_W, CMP_A_AK,  0x0A, 0x01, 0, 0, 0 },    /* CNTL1: one 14-bit measurement */
};
static const step_t set_lsm303[] = {
    { OP_W, CMP_A_ACC, 0x20, 0x37, 0, 0, 0 },    /* CTRL_REG1_A: 25 Hz, x y z on */
    { OP_W, CMP_A_ACC, 0x23, 0x00, 0, 0, 0 },    /* CTRL_REG4_A: +-2 g, little-endian */
    { OP_W, CMP_A_MAG, 0x01, 0xA0, 0, 0, 0 },    /* CRB_REG_M: gain 0xA0 (+-4.7 gauss) */
    { OP_W, CMP_A_MAG, 0x02, 0x00, 0, 0, 0 },    /* MR_REG_M: continuous */
};
static const step_t set_mpu6050[] = {
    { OP_C, CMP_A_MPU, 0x75, 0x68, 0x69, 0x98, 0 },
    { OP_W, CMP_A_MPU, 0x6B, 0x00, 0, 0, 0 },    /* awake */
    { OP_W, CMP_A_MPU, 0x19, 0x07, 0, 0, 0 },
    { OP_W, CMP_A_MPU, 0x1C, 0x00, 0, 0, 0 },
    { OP_W, CMP_A_MPU, 0x1B, 0x00, 0, 0, 0 },
};

static const step_t *steps(uint8_t type, size_t *n)
{
    switch (type) {
    case CMP_MPU9250: *n = sizeof set_mpu9250 / sizeof set_mpu9250[0]; return set_mpu9250;
    case CMP_LSM303:  *n = sizeof set_lsm303 / sizeof set_lsm303[0];   return set_lsm303;
    case CMP_MPU6050: *n = sizeof set_mpu6050 / sizeof set_mpu6050[0]; return set_mpu6050;
    default: *n = 0; return NULL;
    }
}

static int wr1(cmp_t *c, uint8_t a7, uint8_t reg, uint8_t v)
{
    const uint8_t b[2] = { reg, v };
    return c->bus->wr(c->bus->ctx, a7, b, 2);
}

static int rd(cmp_t *c, uint8_t a7, uint8_t reg, uint8_t *d, size_t n)
{
    return c->bus->rd(c->bus->ctx, a7, reg, d, n);
}

static void busy(cmp_t *c)
{
    if (c->probe.busy < 255u) c->probe.busy++;
}

BANK2_CODE void cmp_init(cmp_t *c, const cmp_bus_t *bus)
{
    memset(c, 0, sizeof *c);
    c->bus = bus;
    c->probe.magic = CMP_PROBE_MAGIC;
    c->probe.state = CMP_S_PROBE;
}

/* The stock's three steps (0x0805FD18), each always run here so the probe holds
 * every answer, plus two read-only id reads; all again from the start when busy. */
BANK2_CODE static int probe(cmp_t *c)
{
    cmp_probe_t p = c->probe;
    int r;
    if ((r = rd(c, CMP_A_MPU, 0x75, &p.who1, 1)) == CMP_BUSY) return CMP_BUSY;
    p.who1_ok = r == CMP_OK;
    if ((r = c->bus->wr(c->bus->ctx, CMP_A_ACC, NULL, 0)) == CMP_BUSY) return CMP_BUSY;
    p.acc_ack = r == CMP_OK;
    if ((r = rd(c, CMP_A_MPU, 0x75, &p.who2, 1)) == CMP_BUSY) return CMP_BUSY;
    p.who2_ok = r == CMP_OK;
    if ((r = rd(c, CMP_A_ACC, 0x0F, &p.acc_id, 1)) == CMP_BUSY) return CMP_BUSY;
    p.acc_id_ok = r == CMP_OK;
    if ((r = rd(c, CMP_A_MAG, 0x0A, p.mag_id, 3)) == CMP_BUSY) return CMP_BUSY;
    p.mag_id_ok = r == CMP_OK;
    if (p.who1_ok && (p.who1 == 0x71 || p.who1 == 0x73)) p.type = CMP_MPU9250;
    else if (p.acc_ack) p.type = CMP_LSM303;
    else if (p.who2_ok && (p.who2 == 0x68 || p.who2 == 0x69 || p.who2 == 0x98)) p.type = CMP_MPU6050;
    else p.type = CMP_NONE;
    p.done = 1;
    p.state = p.type == CMP_NONE ? CMP_S_ABSENT : CMP_S_SETUP;
    c->probe = p;
    return CMP_OK;
}

BANK2_CODE int cmp_tick(cmp_t *c, uint32_t now_ms)
{
    cmp_probe_t *p = &c->probe;
    if (p->state == CMP_S_PROBE) {
        if (probe(c) == CMP_BUSY) {
            busy(c);
            if (p->busy >= CMP_BUSY_MAX) { p->done = 1; p->state = CMP_S_FAILED; }
        }
        return p->state;
    }
    if (p->state != CMP_S_SETUP || (int32_t)(now_ms - c->wait_until) < 0)
        return p->state;
    size_t n;
    const step_t *s = steps(p->type, &n);
    if (c->step >= n) { p->state = CMP_S_READY; return p->state; }
    s += c->step;
    int r;
    uint8_t v = 0;
    if (s->op == OP_W)
        r = wr1(c, s->a7, s->reg, s->v0);
    else if ((r = rd(c, s->a7, s->reg, &v, 1)) == CMP_OK && v != s->v0 && v != s->v1 && v != s->v2)
        r = CMP_NACK;
    if (s->op == OP_C && s->a7 == CMP_A_AK && r != CMP_BUSY) p->ak_wia = v;
    if (r == CMP_BUSY) {
        busy(c);
        if (p->busy >= CMP_BUSY_MAX) { p->err = (uint8_t)(c->step + 1u); p->state = CMP_S_FAILED; }
        return p->state;
    }
    if (r != CMP_OK) { p->err = (uint8_t)(c->step + 1u); p->state = CMP_S_FAILED; return p->state; }
    c->wait_until = now_ms + s->wait_ms;
    if (++c->step >= n && s->wait_ms == 0) p->state = CMP_S_READY;
    return p->state;
}

static int16_t be16(const uint8_t *b) { return (int16_t)(uint16_t)((uint16_t)b[0] << 8 | b[1]); }
static int16_t le16(const uint8_t *b) { return (int16_t)(uint16_t)((uint16_t)b[1] << 8 | b[0]); }

/* One read; CMP_OK and *o filled, or why not. */
BANK2_CODE static int sample(cmp_t *c, cmp_out_t *o)
{
    uint8_t b[7];
    float acc[3], mag[3];
    int r;
    if (c->probe.type == CMP_LSM303) {
        if ((r = rd(c, CMP_A_ACC, 0xA8, b, 6)) != CMP_OK) return r;   /* OUT_X_L_A on, address step */
        for (int i = 0; i < 3; i++) acc[i] = (float)(le16(b + 2 * i) / 16);
        if ((r = rd(c, CMP_A_MAG, 0x03, b, 6)) != CMP_OK) return r;   /* X, Z, Y, high byte first */
        const int16_t x = be16(b), z = be16(b + 2), y = be16(b + 4);
        if (x == -4096 || y == -4096 || z == -4096) return CMP_NACK;  /* overflow */
        mag[0] = x / 450.0f; mag[1] = y / 450.0f; mag[2] = z / 400.0f; /* LSB/gauss at gain 0xA0 */
        cmp_solve(acc, mag, o);
        return CMP_OK;
    }
    if ((r = rd(c, CMP_A_MPU, 0x3B, b, 6)) != CMP_OK) return r;       /* ACCEL_XOUT_H on */
    for (int i = 0; i < 3; i++) acc[i] = be16(b + 2 * i);
    if (c->probe.type == CMP_MPU6050) { cmp_solve(acc, NULL, o); return CMP_OK; }
    if ((r = rd(c, CMP_A_AK, 0x02, b, 1)) != CMP_OK) return r;        /* ST1 */
    if (b[0] & 1u) {
        if ((r = rd(c, CMP_A_AK, 0x03, b, 7)) != CMP_OK) return r;    /* HXL..HZH, ST2 */
        if (!(b[6] & 0x08u)) {                                        /* no overflow */
            for (int i = 0; i < 3; i++) c->mag[i] = le16(b + 2 * i);
            c->mag_ok = 1;
        }
        if ((r = wr1(c, CMP_A_AK, 0x0A, 0x01)) != CMP_OK) return r;   /* the next measurement */
    }
    if (!c->mag_ok) { cmp_solve(acc, NULL, o); return CMP_OK; }
    /* the AK8963's axes in the accelerometer's frame: x = its y, y = its x, z = -z */
    mag[0] = c->mag[1]; mag[1] = c->mag[0]; mag[2] = -(float)c->mag[2];
    cmp_solve(acc, mag, o);
    return CMP_OK;
}

BANK2_CODE int cmp_read(cmp_t *c, uint32_t now_ms, cmp_out_t *o)
{
    memset(o, 0, sizeof *o);
    if (c->probe.state != CMP_S_READY) return 0;
    if (!c->have_read || now_ms - c->last_read >= CMP_READ_MS) {
        cmp_out_t t;
        memset(&t, 0, sizeof t);
        const int r = sample(c, &t);
        if (r == CMP_OK) {
            c->out = t;
            c->have_read = 1;
            c->last_read = now_ms;
            c->probe.reads_ok++;
        } else {
            c->probe.reads_bad++;
        }
    }
    if (!c->have_read || now_ms - c->last_read >= CMP_STALE_MS) return 0;
    *o = c->out;
    return 1;
}

static int16_t dd_of(float rad) { return (int16_t)lroundf(rad * (1800.0f / 3.14159265f)); }

BANK2_CODE void cmp_solve(const float acc[3], const float *mag, cmp_out_t *o)
{
    o->heading = o->attitude = 0;
    const float n = sqrtf(acc[0] * acc[0] + acc[1] * acc[1] + acc[2] * acc[2]);
    if (!(n > 0.0f)) return;
    const float u[3] = { acc[0] / n, acc[1] / n, acc[2] / n };   /* up, in the sensor's frame */
    o->pitch_dd = dd_of(asinf(u[0] > 1.0f ? 1.0f : u[0] < -1.0f ? -1.0f : u[0]));
    o->roll_dd = dd_of(atan2f(u[1], u[2]));
    o->attitude = 1;
    if (!mag) return;
    /* east = mag x up, north = up x east; the heading of the x axis is atan2(east.x, north.x) */
    const float e[3] = { mag[1] * u[2] - mag[2] * u[1], mag[2] * u[0] - mag[0] * u[2], mag[0] * u[1] - mag[1] * u[0] };
    const float nx = u[1] * e[2] - u[2] * e[1];
    if (e[0] == 0.0f && nx == 0.0f) return;
    int h = dd_of(atan2f(e[0], nx));
    h %= 3600;
    if (h < 0) h += 3600;
    o->heading_dd = (uint16_t)h;
    o->heading = 1;
}
