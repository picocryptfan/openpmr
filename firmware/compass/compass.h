/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the compass and motion sensor on the soft I2C bus,
 * probed and set up as the stock V3.7.6 image does (docs/reports/compass.md).
 *
 * The stock looks for three parts, in this order, and numbers them so:
 *   1 MPU-9250 class: WHO_AM_I (7-bit 0x68, register 0x75) reads 0x71 or 0x73;
 *     its AK8963 magnetometer at 7-bit 0x0C behind the I2C bypass.
 *   2 LSM303DLHC class: 7-bit 0x19 (the stock's 8-bit 0x32) answers its address;
 *     the accelerometer there, the magnetometer at 7-bit 0x1E (8-bit 0x3C).
 *   3 MPU-6050 class: WHO_AM_I reads 0x68, 0x69 or 0x98; no magnetometer.
 * The probe only reads (and sends one address with no data). cmp_tick then runs
 * the stock's set-up writes for the part found, one step a call, the waits on
 * the caller's clock. cmp_read reads the part and works out heading (types 1
 * and 2) and pitch and roll (all three).
 *
 * The bus calls return CMP_OK, CMP_BUSY (nothing sent: another transaction
 * holds the bus; tried again on the next call) or CMP_NACK.
 */
#ifndef COMPASS_H
#define COMPASS_H
#include <stddef.h>
#include <stdint.h>

enum { CMP_OK = 0, CMP_NACK = -1, CMP_BUSY = -2 };
enum { CMP_NONE = 0, CMP_MPU9250 = 1, CMP_LSM303 = 2, CMP_MPU6050 = 3 };
enum { CMP_S_PROBE = 0, CMP_S_SETUP, CMP_S_READY, CMP_S_ABSENT, CMP_S_FAILED };

#define CMP_A_MPU   0x68u   /* 7-bit addresses */
#define CMP_A_AK    0x0Cu
#define CMP_A_ACC   0x19u
#define CMP_A_MAG   0x1Eu
#define CMP_PROBE_MAGIC 0x31504D43u   /* "CMP1" little-endian */
#define CMP_BUSY_MAX    200u          /* busy answers before the probe or set-up gives up */
#define CMP_READ_MS     200u          /* reads no closer than this */

typedef struct {
    /* a write (n may be 0: the address alone) and a register read */
    int (*wr)(void *ctx, uint8_t a7, const uint8_t *d, size_t n);
    int (*rd)(void *ctx, uint8_t a7, uint8_t reg, uint8_t *d, size_t n);
    void *ctx;
} cmp_bus_t;

/* What the start-up probe read: 24 bytes, for an SWD read (layout fixed). */
typedef struct {
    uint32_t magic;        /* +0  CMP_PROBE_MAGIC once cmp_init ran */
    uint8_t done;          /* +4  1 once the probe ran */
    uint8_t type;          /* +5  CMP_NONE..CMP_MPU6050, the stock's numbers */
    uint8_t who1, who1_ok; /* +6  0x68 reg 0x75, the stock's first read; ok 1 when acknowledged */
    uint8_t acc_ack;       /* +8  1 when 7-bit 0x19 acknowledged its address (the stock's second step) */
    uint8_t who2, who2_ok; /* +9  0x68 reg 0x75 again (the stock's third step) */
    uint8_t acc_id, acc_id_ok;   /* +11 0x19 reg 0x0F (an LIS3DH-class WHO_AM_I, 0x33) */
    uint8_t mag_id[3], mag_id_ok;/* +13 0x1E regs 0x0A-0x0C ("H43" on an LSM303DLHC); ok at +16 */
    uint8_t busy;          /* +17 busy answers seen (capped at 255) */
    uint8_t state;         /* +18 CMP_S_* */
    uint8_t err;           /* +19 the set-up step that failed (1-based), 0 none */
    uint8_t ak_wia;        /* +20 the AK8963's WIA read in set-up (0x48), 0 before */
    uint8_t reads_ok;      /* +21 good reads, wraps */
    uint8_t reads_bad;     /* +22 failed or refused reads, wraps */
    uint8_t pad;           /* +23 */
} cmp_probe_t;

typedef struct {
    uint8_t heading, attitude;  /* 1 when each below holds a value */
    uint16_t heading_dd;        /* magnetic, degrees x 10, 0-3599 */
    int16_t pitch_dd, roll_dd;  /* degrees x 10 */
} cmp_out_t;

typedef struct {
    cmp_probe_t probe;          /* first, so the struct's symbol is the probe's */
    const cmp_bus_t *bus;
    uint8_t step;               /* the next set-up step */
    uint32_t wait_until, last_read;
    uint8_t have_read;
    int16_t mag[3];             /* the AK8963's last good sample (its single measurements) */
    uint8_t mag_ok;
    cmp_out_t out;              /* the last good answer */
} cmp_t;

void cmp_init(cmp_t *c, const cmp_bus_t *bus);
/* the probe, then one set-up step a call once its wait is over; returns the state */
int cmp_tick(cmp_t *c, uint32_t now_ms);
/* reads the part (no closer than CMP_READ_MS) into *o; 1 when *o holds an answer
 * from this or an earlier read, 0 when none (no part, not set up, or every read failed) */
int cmp_read(cmp_t *c, uint32_t now_ms, cmp_out_t *o);
/* heading and attitude from an accelerometer and a magnetometer sample in the same
 * right-handed frame (z out of the board's face, reading +1 g lying flat): the
 * heading of the x axis, tilt-compensated; mag NULL for attitude only. */
void cmp_solve(const float acc[3], const float *mag, cmp_out_t *o);
#endif
