/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the channel store in flash sectors 12-13 behind channel_manager.
 *
 * Records are the 116 stock bytes, kept as they are (firmware/chanstore).
 * Writes run in the main loop, from code in bank 1 (firmware/include/bank2.h). A save
 * appends 4 flash words. A program or erase in bank 2 holds up the main loop;
 * interrupts run on from bank 1. A copy, like an erase, never runs in TX.
 * A refused save is reported (CHAN_NOT_STORED, a note on the screen), never lost
 * without a word. Every word read at open is probed first (Pmr171Flash_ChanReadable).
 * An erase (a 128 KB sector, seconds) runs only when no TX is on: at boot, at
 * power-off, or in RX when a save can't wait for it; a save that meets TX
 * waits here and is written once TX ends or at power-off.
 */
#include "uhsdr_board.h"     /* first: UHSDR's own bool, as every other unit sees ts */
#include "uhsdr_flash.h"
#include "config_storage.h"  /* NB_OF_VAR */
#include "pmr171_chan_glue.h"
#include "channel_manager.h"
#include "chanstore.h"
#include "chs2.h"
#include "chanimport.h"
#include "calib.h"
#include "cat_proto.h"
#include "pmr171_tune_glue.h"
#include "alertline.h"        /* layout-11: UK_ALERT_LOST */
#include "pmr171_fault.h"
#include "settings.h"          /* store-asks 1: a lost setting's row name */
#include <string.h>

_Static_assert(sizeof(chan_record_t) == 116, "the stock record is the store's record");

#define CHAN_FLASH_BASE 0x08000000u
#define CHAN_WAIT       8u          /* saves that can wait for an erase */

_Static_assert(CHAN_EXT_SIZE == CHANSTORE_EXT_SIZE, "channel_manager's ext is the store's");

static struct chs2 cs;          /* store-v2: channels, settings and keys in one store */
#ifdef PMR171_DEV_PEEK
#include "pmr171_devpeek_glue.h"
DPK_NO(cs);   /* PEEK never reads it: every setting's stored value, the calibration among them */
#endif
static bool cs_open;
static bool cs_closed;            /* faults in a row at boot (PMR171_FAULTS_CLOSE): not opened */
static bool looked, moved, move_due;     /* store-next: the store opened (read only) at this start; its move not run yet */
static bool first_start;          /* no store of ours at this boot */
static const char *note;           /* for the screen, once */
static uint16_t import_skipped;    /* records out of range at the last import */
static struct { uint16_t idx; chan_record_t rec; } waiting[CHAN_WAIT];
static uint8_t n_waiting;

static const uint8_t *g_map(void *c, unsigned sec)
{
    (void)c;
    return (const uint8_t *)(CHAN_FLASH_BASE + sec * CHANSTORE_SECTOR_SIZE);
}

static int g_prog(void *c, unsigned sec, uint32_t off, const uint8_t w[CHANSTORE_FW])
{
    (void)c;
    uint32_t words[CHANSTORE_FW / 4];
    memcpy(words, w, sizeof words);
    return Pmr171Flash_ChanProgram(CHAN_FLASH_BASE + sec * CHANSTORE_SECTOR_SIZE + off, words);
}

static int g_erase(void *c, unsigned sec)
{
    (void)c;
    return Pmr171Flash_ChanErase(sec);
}

static int g_readable(void *c, unsigned sec, uint32_t off)
{
    (void)c;
    return Pmr171Flash_ChanReadable(CHAN_FLASH_BASE + sec * CHANSTORE_SECTOR_SIZE + off);
}

static const struct chanstore_flash flash_ops = { NULL, g_map, g_prog, g_erase, g_readable };

static int refused(void)
{
    note = "CH NOT SAVED";
    return -1;
}

static bool may_erase(void)
{
    return ts.txrx_mode != TRX_MODE_TX;
}

/* sector 14, read only: every flash word probed before calib_parse reads it, so a
 * stock save cut by a power loss (a double ECC word) means no block, not a fault */
static bool import_ready(void)
{
    return Pmr171Flash_Readable(CALIB_STORE_ADDR, CALIB_STORE_SIZE)
        && chanimport_valid((const uint8_t *)CALIB_STORE_ADDR, CALIB_STORE_SIZE);
}

static bool import_stock(void)
{
    const uint8_t *blk = (const uint8_t *)CALIB_STORE_ADDR;
    if (!import_ready())
        return false;
    const rfp_tune_limits_t t = Pmr171Tune_Limits();
    struct chanimport im = { blk, CALIB_STORE_SIZE, t.lo_hz, t.hi_hz, CAT_M_DMR, 0 };
    const bool ok = chs2_rebuild(&cs, chanimport_src, &im, true) == CHS_OK;
    import_skipped = im.skipped;
    return ok;
}

/* store-v2: the migration's sources, read only (uhsdr_flash.c, sectors 10-11). layout-11: the image may fill 10-11;
 * a page in a sector it reaches reads as absent, so an image that ends in sector 9 still moves the old settings. */
static bool v1_setting(void *c, uint16_t id, uint16_t *v) { (void)c; return Pmr171Flash_V1Setting(id, v) == 1; }
/* after Reset store: none. The old page keeps each key as it was at the first move, one cleared since included (review of #414) */
static int v1_key(void *c, uint8_t slot, uint8_t rec[48])
{
    (void)c;
    if (!Pmr171Fault_NoKeys())
        return Pmr171Flash_V1Key(slot, rec);
    memset(rec, 0, 48);
    return 0;
}
static struct chanimport mig_im;
/* store-next (review-366 L4): what the move copied is all there was: no wait for the bank ran out while it read */
static bool v1_whole(void *c) { (void)c; return Pmr171Flash_V1Whole() != 0; }
static struct chs2_v1 mig_src = { NULL, v1_setting, v1_key, NULL, &mig_im, v1_whole };

/* store-v2-fix-3 2: the fault path's store mark over every use of the store, not only its open
 * (Flash_Init's settings, the keys, the channel loads, Poll's flush): a fault in one before the
 * boot gets through (15 s) counts toward closing it. A use inside another marks once. */
static uint8_t store_depth;
static void store_in(void) { if (store_depth++ == 0u) Pmr171Fault_StoreBegin(); }
static void store_out(void) { if (store_depth != 0u && --store_depth == 0u) Pmr171Fault_StoreEnd(); }

/* store-asks 1: one lost save whose word still reads names its setting on a second line, the
 * Settings row's label (under ST_LABEL_W, so it fits the note's line); otherwise the note as before */
#define LOST_NOTE "SAVE LOST: OLDER VALUE USED"
static char lost_buf[sizeof LOST_NOTE + ST_LABEL_W];
/* fix-123-1 4: ids that hold several switches, one per bit (ui_configuration.h: EEPROM_FLAGS1,
 * EEPROM_FLAGS2, EEPROM_EXPFLAGS1, EEPROM_CW_DECODER_FLAGS): no one row names them */
static const uint16_t flag_ids[] = { 170, 298, 427, 430 };
static const char *lost_note(void)
{
    int id = chs2_lost_set(&cs);
    for (unsigned i = 0; i < sizeof flag_ids / sizeof flag_ids[0]; i++)
        if (id == (int)flag_ids[i])
            id = -1;
    int row = -1;                                /* fix-123-1 4: an id that holds several settings: none named */
    for (unsigned i = 0; id >= 0 && i < ST_ROWS; i++)
        if (st_table[i].key == (unsigned)id)
            row = row < 0 ? (int)i : ST_ROWS;
    if (row == ST_ROWS)
        row = -1;
    const char *l = row >= 0 ? st_table[row].label : NULL;
    const size_t n = l != NULL ? strlen(l) : 0u;
    if (n == 0u || n >= ST_LABEL_W)
        return LOST_NOTE;
    memcpy(lost_buf, LOST_NOTE "\n", sizeof LOST_NOTE);
    memcpy(lost_buf + sizeof LOST_NOTE, l, n + 1u);
    return lost_buf;
}

/* the mark ends once our copy is the store: from there on the slots are the store's own */
static void no_keys_done(void)
{
    if (chs2_in_use(&cs) && Pmr171Fault_NoKeys())
        Pmr171Fault_NoKeysSet(0);
}
/* reads only */
static void chan_look(void)
{
    const uint32_t stuck = Pmr171Flash_Stuck();
    cs_open = chs2_open(&cs, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B,
                             CHANSTORE_MODEL_PMR171) == CHS_OK;
    if (cs_open && Pmr171Flash_Stuck() != stuck) {   /* a read that ran out looks like no store: never moved over, no Reset store */
        cs_open = false;
        note = "STORE NOT READ, TX OFF\nSWITCH OFF AND ON";
    }
    if (!cs_open)
        return;
    if (chs2_damaged(&cs)) {                     /* fix-6-1 2: a flash fault in our newest copy: closed, so */
        cs_open = false;                         /* no settings load (TX off) and nothing is erased until */
        cs_closed = true;                        /* the user picks Reset store (Pmr171Chan_ResetStore) */
        note = "STORE DAMAGED, TX OFF";
        return;
    }
    if (chs2_readonly(&cs))                      /* another layout: kept, saves refused; with no CHS2 copy */
        note = chs2_in_use(&cs) ? "CH STORE READ ONLY" : "STORE READ ONLY, TX OFF";   /* no settings: TX off */
    else if (chs2_lost(&cs))                     /* fix-6-2 2: a save in the log failed its check: shown once, */
        note = lost_note();                      /* TX stays on; the next copy keeps the older value */
    else if (chs2_alone(&cs) == 2u)              /* stock-back-4: the start then makes the second copy again, so it is said once */
        note = "STORE MAY BE OLD: CHECK SETTINGS";
    move_due = chs2_needs_migration(&cs);
    no_keys_done();
}

_Static_assert(NB_OF_VAR <= CHS2_SETTINGS, "a settings id past the store's table would not be moved in or kept");
/* once: the settings page, its keys and CHS1 (or the stock's channels) move in */
static void chan_move(void)
{
    if (move_due) {
        move_due = false;
        const bool had = Pmr171Flash_V1Begin() != 0;
        first_start = chs2_import_ok(&cs);        /* only when neither sector holds our magic */
        if (first_start && import_ready()) {
            const rfp_tune_limits_t t = Pmr171Tune_Limits();
            mig_im = (struct chanimport){ (const uint8_t *)CALIB_STORE_ADDR, CALIB_STORE_SIZE, t.lo_hz, t.hi_hz, CAT_M_DMR, 0 };
            mig_src.chan = chanimport_src;
        }
        int r = chs2_migrate(&cs, &mig_src, true);
        if (r == CHS_ERR_FLASH && Pmr171Flash_V1Whole()) {   /* store-next-4: a write or the erase failed: once more, */
            mig_im.skipped = 0;                  /* the whole copy with its erase, before TX is off for this start */
            r = chs2_migrate(&cs, &mig_src, true);
        }
        if (r != CHS_OK)
            note = "STORE NOT MOVED, TX OFF: RESTART";   /* the old stores stay whole: the next boot tries again */
        /* layout-11: an earlier OpenPMR's channels and no settings page: those releases always have one, so something
         * was written over it (a USB stick with a bigger file, ours or the stock's). Said once, at the start that moves
         * the channels, whatever this image's size: until a key (UiDriver_StoreNote). */
        else if (!had && !first_start)
            note = UK_ALERT_LOST;
        import_skipped = mig_im.skipped;
        no_keys_done();
    }
    (void)chs2_service(&cs, may_erase());   /* boot: an erase left from the last session */
}
static void store_look(void)
{
    looked = true;
    /* store-v2-fix 1: shut when PMR171_FAULTS_CLOSE starts in a row faulted inside the store's own code;
     * the settings then load as defaults, so the TX policy keeps TX off (config store ERROR) */
    /* store-asks 2: or as many start-up faults in a row of any cause (Pmr171Fault_Count), as before the new
     * store; a boot that gets through clears that count, so a fault then a good start never adds up */
    if (Pmr171Fault_StoreFaults() >= PMR171_FAULTS_CLOSE || Pmr171Fault_Count() >= PMR171_FAULTS_CLOSE) {
        cs_closed = true;
        note = "STORE CLOSED, TX OFF\nSWITCH OFF AND ON";   /* fix-123-1 3: the count goes at a power-off */
        return;
    }
    store_in();
    chan_look();
    store_out();
}

/* the look once a start; the move and a waiting erase right after it, or at the first call after MoveDue */
void Pmr171Chan_Init(void)
{
    if (!looked) {
        store_look();
    }
    if (!cs_open || moved)
        return;
    moved = true;
    store_in();
    chan_move();
    store_out();
}

int Pmr171Chan_Closed(void)
{
    return cs_closed ? 1 : 0;
}

/* fix-123-1 2: worked out from the store each time, so a save that completes the move ends the offer */
int Pmr171Chan_ResetOffer(void)
{
    /* store-next-4: damaged, a good copy beside it that Reset store keeps. store-next-5: ours; an older build's copy, there
     * until our first copy, is from before the move, as offer 5's question says */
    if (cs_closed)
        return chs2_keeps_ours(&cs) ? 4 : chs2_damaged(&cs) ? 5 : 1;   /* store-next-7: 5, switching off and on doesn't help it */
    if (!cs_open)
        return 0;
    if (chs2_readonly(&cs) && !chs2_in_use(&cs))
        return 2;                                /* STORE READ ONLY, TX OFF: another build's store */
    if (chs2_needs_migration(&cs) && !chs2_blank(&cs))
        return 3;                                /* fix-123-1 1: not moved, the earlier build's channels kept */
    return 0;                                    /* not moved with no old store: a restart tries again */
}

static int erase_sectors(unsigned m)
{
    return ((m & 1u) && Pmr171Flash_ChanErase(CHANSTORE_SECTOR_A) != 0)
        || ((m & 2u) && Pmr171Flash_ChanErase(CHANSTORE_SECTOR_B) != 0) ? -1 : 0;
}

/* the copy to erase last: the one in use, or beside a damaged store the good one */
static unsigned keep_last(void)
{
    unsigned used = chs2_used_sector(&cs);
    if (cs.fl == NULL) {                         /* closed before it was opened: the headers alone say which copy is newer */
        store_in();
        used = chs2_newest_sector(&flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B);
        store_out();
    }
    return (used ? used : chs2_good_sectors(&cs)) & 3u;
}

/* store-v2-fix-3 5: the way out of a closed store, the user's choice after a confirm. Only sectors
 * 12 and 13 are erased (on a damaged store only the damaged one when the other holds a good copy); the store's fault count is cleared, so the restart the caller makes opens
 * the store and migrates the settings from 10-11 (only read) and the stock channels again. The key slots
 * there are left out (review of #414: one cleared since the first move came back), but for offer 3, whose
 * store never moved; offer 4 keeps our good copy, its keys with it. 0: not closed, in TX, or an erase
 * failed (the store stays closed). */
int Pmr171Chan_ResetStore(void)
{
    const int offer = Pmr171Chan_ResetOffer();
    if (offer == 0 || !may_erase())   /* store-asks 3: another build's store too, after its confirm */
        return 0;
    /* fix-6-2 4: a damaged store keeps a good copy beside it (ours, or CHS1 with test.11's channels) */
    const unsigned m = chs2_damaged(&cs) ? chs2_reset_sectors(&cs) : 3u;
    /* fix-123-1 1: the copy in use last, so a failed erase stops with it whole; with two good CHS1 copies
     * only the newer one is in use, and the older one is the move's target (review of #123) */
    const unsigned keep = keep_last();
    Pmr171Fault_NoKeysSet(offer != 3 && offer != 4);   /* before the erase: a restart in the middle finds it */
    if (erase_sectors(m & ~keep) != 0 || erase_sectors(m & keep) != 0) {
        Pmr171Fault_NoKeysSet(0);
        return 0;
    }
    Pmr171Fault_StoreClear();
    return 1;
}

/* Back to the stock firmware, after the radio's own yes: sectors 12 and 13 erased, the copy in use last, so a cut
 * or an erase that fails before it leaves the store whole. Then the store is closed for this start whatever the
 * erase said, so nothing is saved into a blank or half-erased sector while OpenPMR still runs. 0 done, -1 refused
 * (in TX) or an erase failed. */
int Pmr171Chan_EraseForStock(void)
{
    if (!may_erase())
        return -1;
    const unsigned keep = keep_last();
    n_waiting = 0;
    const int r = erase_sectors(3u & ~keep) != 0 || erase_sectors(keep) != 0 ? -1 : 0;
    cs_open = false;
    note = "STORE ERASED FOR THE STOCK\nSWITCH OFF AND ON";
    return r;
}

void Pmr171Chan_Restart(void)
{
    NVIC_SystemReset();
}

int Pmr171Chan_ImportStock(void)
{
    if (!cs_open || !may_erase() || !import_ready())
        return 0;                                /* no import: the waiting saves stay */
    n_waiting = 0;
    store_in();
    const bool ok = import_stock();
    store_out();
    return ok ? 1 : 0;
}

static void c_load(uint16_t idx, chan_record_t *r)
{
    for (int i = n_waiting - 1; i >= 0; i--)
        if (waiting[i].idx == idx) {
            *r = waiting[i].rec;
            return;
        }
    const uint8_t *p = cs_open ? chs2_get(&cs, idx) : NULL;
    if (p)
        memcpy(r, p, sizeof *r);
}

static int wait_save(uint16_t idx, const chan_record_t *r)
{
    for (uint8_t i = 0; i < n_waiting; i++)
        if (waiting[i].idx == idx) {
            waiting[i].rec = *r;
            return 0;
        }
    if (n_waiting >= CHAN_WAIT)
        return refused();                /* a ninth waiting save: refused, not dropped */
    waiting[n_waiting].idx = idx;
    waiting[n_waiting].rec = *r;
    n_waiting++;
    return 0;
}

static int c_store(uint16_t idx, const chan_record_t *r)
{
    if (!cs_open)
        return refused();
    if (n_waiting)
        return wait_save(idx, r);
    const int e = chs2_put(&cs, idx, (const uint8_t *)r, may_erase());
    if (e == CHS_BUSY)
        return wait_save(idx, r);
    return e == CHS_OK ? 0 : refused();
}

static bool c_load_ext(uint16_t idx, uint8_t ext[CHAN_EXT_SIZE])
{
    return cs_open && chs2_get_ext(&cs, idx, ext);   /* copied out (an inline ext is not 16 bytes in flash) */
}

/* Not queued: in TX a copy can't run, so a save that needs one is refused. */
static int c_store_ext(uint16_t idx, const uint8_t ext[CHAN_EXT_SIZE])
{
    if (!cs_open)
        return refused();
    return chs2_put_ext(&cs, idx, ext, may_erase()) == CHS_OK ? 0 : refused();
}

/* false: a waiting save failed and is lost */
static bool flush(bool erase_ok)
{
    bool ok = true;
    while (n_waiting) {
        const int e = chs2_put(&cs, waiting[0].idx, (const uint8_t *)&waiting[0].rec, erase_ok);
        if (e == CHS_BUSY)
            return ok;
        if (e != CHS_OK) {
            (void)refused();             /* answered as queued, then refused: the note says so */
            ok = false;
        }
        memmove(&waiting[0], &waiting[1], (size_t)(n_waiting - 1) * sizeof waiting[0]);
        n_waiting--;
    }
    return ok;
}

/* pf2-fix, for SWD: the sector (12 or 13) whose erase failed CHANSTORE_ERASE_TRIES (3) times in a
 * row, or the copies into it CHS2_COPY_TRIES (3), and is no longer tried until the next boot; 0 none. Saves that need it are refused. */
volatile uint32_t pmr171_chan_erase_stuck __attribute__((used));

void Pmr171Chan_Poll(void)
{
    static bool boot_ok;
    if (!boot_ok && HAL_GetTick() > 15000u) {   /* 15 s in the main loop: the boot got through */
        boot_ok = true;
        Pmr171Fault_BootDone();
    }
    store_in();
    if (cs_open && n_waiting && may_erase())
        (void)flush(true);
    if (cs_open)
        pmr171_chan_erase_stuck = chs2_erase_stuck(&cs);
    store_out();
}

int Pmr171Chan_PowerOff(void)
{
    if (!cs_open)
        return 1;                                /* nothing waits: every save was refused */
    store_in();
    const bool ok = flush(true) && n_waiting == 0;
    (void)chs2_service(&cs, true);
    store_out();
    return ok ? 1 : 0;
}

uint16_t Pmr171Chan_ImportSkipped(void)
{
    return import_skipped;
}

const char *Pmr171Chan_Note(void)
{
    const char *n = note;
    note = NULL;
    return n;
}

/* chan-capacity: a record and its ext stored together or not at all (chanstore_put_both). Not
 * queued, as c_store_ext; refused while a save of the channel waits, which would land after it. */
static int c_store_both(uint16_t idx, const chan_record_t *r, const uint8_t ext[CHAN_EXT_SIZE])
{
    if (!cs_open)
        return refused();
    for (uint8_t i = 0; i < n_waiting; i++)
        if (waiting[i].idx == idx)
            return refused();
    return chs2_put_both(&cs, idx, (const uint8_t *)r, ext, may_erase()) == CHS_OK ? 0 : refused();
}

static void m_load(uint16_t idx, chan_record_t *r) { store_in(); c_load(idx, r); store_out(); }
static int m_store(uint16_t idx, const chan_record_t *r) { store_in(); const int e = c_store(idx, r); store_out(); return e; }
static bool m_load_ext(uint16_t idx, uint8_t ext[CHAN_EXT_SIZE]) { store_in(); const bool ok = c_load_ext(idx, ext); store_out(); return ok; }
static int m_store_ext(uint16_t idx, const uint8_t ext[CHAN_EXT_SIZE]) { store_in(); const int e = c_store_ext(idx, ext); store_out(); return e; }
static int m_store_both(uint16_t idx, const chan_record_t *r, const uint8_t ext[CHAN_EXT_SIZE])
{
    store_in();
    const int e = c_store_both(idx, r, ext);
    store_out();
    return e;
}
static const struct chan_backend backend = { m_load, m_store, NULL, m_load_ext, m_store_ext, m_store_both };

const struct chan_backend *Pmr171Chan_Backend(void)
{
    return &backend;
}

int Pmr171Chan_IsChs2(void) { return cs_open && chs2_in_use(&cs) ? 1 : 0; }
int Pmr171Chan_NewStore(void)
{
    return Pmr171Chan_IsChs2() || chs2_there(&flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B) ? 1 : 0;
}

/* store-v2: UHSDR's settings and the key slots (uhsdr_flash.c's wrappers) */
int Pmr171Store_Open(void)
{
    Pmr171Chan_Init();
    /* store-v3-fix-3 2: up only with a CHS2 copy; a read-only store with none (store-v2's 0x82, a later
     * layout, another model's) loads no settings, so the config store is ERROR and TX refused (17) */
    return cs_open && chs2_in_use(&cs) ? 0 : -1;
}

int Pmr171Store_SetGet(uint16_t id, uint16_t *value)
{
    store_in();
    const int r = cs_open && chs2_set_get(&cs, id, value) ? 1 : 0;
    store_out();
    return r;
}

int Pmr171Store_SetPut(uint16_t id, uint16_t value)
{
    store_in();
    const int r = cs_open && chs2_set_put(&cs, &id, &value, 1, may_erase()) == CHS_OK ? 0 : -1;
    store_out();
    return r;
}

int Pmr171Store_SetPutN(const uint16_t *ids, const uint16_t *values, uint32_t n)
{
    store_in();
    const int r = cs_open && chs2_set_put(&cs, ids, values, n, may_erase()) == CHS_OK ? 0 : -1;
    store_out();
    return r;
}
int Pmr171Store_KeyGet(uint8_t slot, uint8_t rec[48])
{
    if (!cs_open) {
        memset(rec, 0, 48);
        return -1;
    }
    store_in();
    const int r = chs2_key_get(&cs, slot, rec);
    store_out();
    return r;
}

int Pmr171Store_KeyPut(uint8_t slot, const uint8_t rec[48])
{
    store_in();
    const int r = cs_open && chs2_key_put(&cs, slot, rec, may_erase()) == CHS_OK ? 0 : -1;
    store_out();
    return r;
}

/* store-next: settings a save may write with no copy (an erase): six a log word, as SaveBegin to SaveEnd batches
 * them. The autosave waits for a quiet moment when they don't fit (page-roll). */
uint32_t Pmr171Store_SetRoom(void)
{
    return Pmr171Store_Up() && !chs2_readonly(&cs) ? chs2_log_room(&cs) * CHS2_SET_PAIRS : 0u;
}
int Pmr171Store_Up(void) { return cs_open && chs2_in_use(&cs) ? 1 : 0; }
int Pmr171Store_MoveDue(void)
{
    if (!looked)
        store_look();
    return move_due ? 1 : 0;
}
int Pmr171Store_StartFull(void)
{
    return Pmr171Store_Up() && !chs2_readonly(&cs) && (chs2_start_full(&cs) || chs2_alone(&cs)) ? 1 : 0;
}
int Pmr171Store_Turn(void)
{
    store_in();
    const int r = Pmr171Store_Up() && chs2_turn(&cs, may_erase()) == CHS_OK ? 0 : -1;
    store_out();
    return r;
}
void Pmr171Store_Diag(uint32_t *sector, uint32_t *used, uint32_t *all)
{
    const int m = Pmr171Store_Up();
    *sector = (m ? cs.sector[cs.active] : 0xFFu) | (uint32_t)chs2_passed(&cs) << 8;   /* store-next-3 */
    *all = CHANSTORE_WORDS;
    *used = m ? CHANSTORE_WORDS - chs2_free_words(&cs) : 0u;
}
