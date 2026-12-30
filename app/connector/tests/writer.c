/* The radio's own update rules for sim_radio.py, as a shared library: the firmware's checks before an update
 * (firmware/fwupdate/serupd.c) and its writer (firmware/fwwriter), on a made-up flash of 16 sectors. Nothing of the rules is
 * written here: this file holds the flash, a clock, and the bytes in and out. */
#include <string.h>
#include "fwprog.h"
#include "serupd.h"

uint8_t w_flash[16 * FW_SECTOR_SIZE];
uint32_t w_erased[16], w_programmed[16];    /* how often each sector was erased, and words written in it */
int w_bad = -1;                             /* a sector whose erase fails */
static uint8_t out[1 << 20];
static size_t n_out;
static uint32_t now;
static fwp_t P;
static fw_begin_t asked;

static int f_erase(void *c, uint32_t s)
{
    (void)c;
    w_erased[s]++;
    if ((int)s == w_bad) return -1;
    memset(w_flash + s * FW_SECTOR_SIZE, 0xFF, FW_SECTOR_SIZE);
    return 0;
}
static int f_program(void *c, uint32_t a, const uint8_t *w)
{
    uint8_t *to = w_flash + (a - FW_FLASH_BASE);
    (void)c;
    w_programmed[(a - FW_FLASH_BASE) / FW_SECTOR_SIZE]++;
    for (uint32_t i = 0; i < FW_WORD; i++) if (to[i] != 0xFF) return -1;    /* a word is written once after its erase */
    memcpy(to, w, FW_WORD);
    return 0;
}
static int f_read(void *c, uint32_t a, uint8_t *d, uint32_t n) { (void)c; memcpy(d, w_flash + (a - FW_FLASH_BASE), n); return 0; }
static uint32_t f_now(void *c) { (void)c; return now; }
static void f_changed(void *c) { (void)c; fwp_push_state(&P); }
static void f_send(void *c, uint8_t link, const uint8_t *p, size_t n)
{
    (void)c; (void)link;
    if (n_out + n <= sizeof out) { memcpy(out + n_out, p, n); n_out += n; }
}
static const fw_ops_t OPS = { f_erase, f_program, f_read, f_now, NULL, f_changed, NULL };

/* The running firmware's answer to an UPDATE_BEGIN's payload: UPDATE_STATE's reason, 0 when it goes on; -1: no such message. */
int w_ask(const uint8_t *p, uint16_t n, uint32_t mv, int in_use, int tx)
{
    struct oproto_msg m;
    const fu_env_t e = { (uint8_t)tx, 0, 0 };
    if (oproto_msg_decode(OP_UPDATE_BEGIN, p, n, &m) != OPE_OK) return -1;
    memset(&asked, 0, sizeof asked);
    asked.size = m.u.upd_begin.size;
    memcpy(asked.sha256, m.u.upd_begin.sha256, 32);
    asked.model = m.u.upd_begin.model;
    asked.variant = m.u.upd_begin.variant;
    asked.chunk = m.u.upd_begin.chunk;
    memcpy(asked.first, m.u.upd_begin.first, 32);
    asked.stock = (m.u.upd_begin.flags & OPROTO_UPD_FLAG_STOCK) != 0;
    asked.erase = asked.stock && (m.u.upd_begin.flags & ~OPROTO_UPD_FLAG_STOCK) != 0;
    const uint8_t r = su_begin_why(&e, &asked, FW_MODEL_PMR171, 0, mv);
    return r == FW_R_NONE && !asked.stock ? fw_room_why(&OPS, asked.size, in_use) : r;
}
int w_stock(void) { return asked.stock; }

static int store_erase(void *c, uint32_t sectors)
{
    for (uint32_t s = 0; s < 16; s++) if (sectors >> s & 1u) f_erase(c, s);
    return 0;
}
/* The notice's end, where fu_notice_poll asks fu_why again; then the hand-over to the writer: su_go's answer, or the writer's. */
int w_go(uint32_t mv, int in_use, int tx)
{
    const fu_env_t e = { (uint8_t)tx, 0, 0 };
    if (fu_why(&e) != FU_W_NONE) return fu_why(&e);
    static fw_handoff_t h;
    fw_config_t cfg;
    const int r = su_go(&h, &asked, FW_LINK_USB, FW_MODEL_PMR171, 0, mv, 1, store_erase, NULL);
    if (r != FW_R_NONE) return r;
    h.store_in_use = in_use ? 1u : 0u;
    n_out = 0;
    fw_config_default(&cfg, h.model, h.variant);
    cfg.floor_mv = h.floor_mv;
    cfg.takeover_links = h.takeover_links;
    cfg.store_in_use = h.store_in_use;
    fwp_init(&P, &OPS, &cfg, h.battery_mv, f_send, NULL);
    return fwp_start_handoff(&P, &h);
}
void w_rx(const uint8_t *p, uint32_t n, uint32_t ms) { now = ms; fwp_rx(&P, FW_LINK_USB, p, n, ms); }
void w_poll(uint32_t ms) { now = ms; fw_poll(&P.fw); }
void w_lost(void) { fwp_link_lost(&P, FW_LINK_USB); n_out = 0; }
int w_done(void) { return fwp_done(&P); }
int w_state(void) { return P.fw.state; }
uint32_t w_take(uint8_t *to)
{
    const uint32_t n = (uint32_t)n_out;
    memcpy(to, out, n_out);
    n_out = 0;
    return n;
}
void w_hash(uint32_t size, uint8_t to[32])
{
    fw_sha256_t s;
    fw_sha256_init(&s);
    fw_sha256_update(&s, w_flash + FW_SECTOR_SIZE, size);
    fw_sha256_final(&s, to);
}
