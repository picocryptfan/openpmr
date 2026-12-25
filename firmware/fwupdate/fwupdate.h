/* Firmware update over USB: the restart into the chip's own USB updater (the ROM's DFU), after a
 * confirm on the radio. Portable C: the glue gives the radio's state and the hardware steps, so the
 * refusals, the confirm and the order of the restart are host-tested (test/test_fwupdate.c).
 * Nothing here writes flash: the ROM does the writing, driven by the web app. */
#ifndef FWUPDATE_H
#define FWUPDATE_H

#include <stdint.h>

#define FU_BOOT_WORD   0x99u      /* the bootloader's BOOT_DFU: at SRAM2_BASE it jumps to the ROM's updater */
#define FU_TIMEOUT_MS  30000u     /* the confirm cancels itself after this long */
#define FU_NOTICE_MS   5000u      /* a link's update: the notice's time before it goes ahead by itself */

enum fu_answer { FU_OK = 0, FU_BUSY = 1, FU_REFUSED = 2 };   /* OK: the confirm is up; BUSY: one already was */
enum fu_why { FU_W_NONE = 0, FU_W_TX = 1, FU_W_TX_PENDING = 2, FU_W_BATTERY = 3 };
enum fu_key { FU_K_NONE = 0, FU_K_CANCEL, FU_K_REFUSED, FU_K_GO };

typedef struct {
    uint8_t tx;            /* transmitting */
    uint8_t tx_pending;    /* a TX request not yet keyed (PTT asked, a link's PTT, a send armed) */
    uint8_t battery_low;   /* a battery reading exists and is under the low-battery warning level */
} fu_env_t;

typedef struct { uint8_t up; uint32_t since_ms; uint8_t notice; } fu_t;   /* notice: up as a link's notice, not the question */

typedef struct {
    void (*save)(void *ctx);                 /* the settings, as the power-off save */
    void (*word)(void *ctx, uint32_t v);     /* the word at SRAM2_BASE */
    void (*barrier)(void *ctx);              /* __DSB */
    void (*clean)(void *ctx);                /* SCB_CleanDCache: without it the word stays in the cache */
    void (*reset)(void *ctx);                /* NVIC_SystemReset: never returns on the radio */
    void *ctx;
} fu_hooks_t;

uint8_t fu_why(const fu_env_t *e);   /* the refusal's reason, FU_W_NONE when the restart may go */
/* A request (the SET row or the link's FW_UPDATE): shows the confirm, or says why not. */
uint8_t fu_request(fu_t *f, const fu_env_t *e, uint32_t now_ms, uint8_t *why);
/* A key while the confirm is up: confirm != 0 for the confirm key, any other cancels. The confirm
 * closes either way; FU_K_GO means the glue restarts now. FU_K_NONE: no confirm was up. */
uint8_t fu_key(fu_t *f, int confirm, const fu_env_t *e, uint8_t *why);
/* A link's request (FW_UPDATE, UPDATE_BEGIN): the same refusals, then a notice instead of the
 * question. Any key on the radio cancels it (fu_key: FU_K_CANCEL whatever the key); after
 * FU_NOTICE_MS it goes ahead by itself (fu_notice_poll), so an update from the app needs no key. */
uint8_t fu_notice(fu_t *f, const fu_env_t *e, uint32_t now_ms, uint8_t *why);
/* The notice's end, once: FU_K_GO (the glue goes ahead as on the question's Yes) or FU_K_REFUSED
 * (the state moved: *why). FU_K_NONE before its time, or with no notice up. */
uint8_t fu_notice_poll(fu_t *f, const fu_env_t *e, uint32_t now_ms, uint8_t *why);
int fu_poll(fu_t *f, uint32_t now_ms);   /* the question's 30 s; never a notice */
/* 1 while the confirm is up: only the radio's own keys may answer, cancel or time it then. A
 * link's keys (the open protocol's KEY) are refused and dropped, as the cable means hands on the
 * radio (docs/serial-update.md section 2). */
int fu_local_only(const fu_t *f);   /* 1 when the confirm just timed out */
/* The restart: refuses as fu_why, else save, word, barrier, cache clean, reset, in that order. */
uint8_t fu_enter(const fu_env_t *e, const fu_hooks_t *h);

/* The question's page and the last screen before the restart (pmr171_uiapps_glue.c draws them):
 * the title, who asked (FU_WHO_FMT with a link's name, or fu_apps_who), two lines on what Yes does,
 * the two keys and the seconds left. */
#define FU_WHO_FMT  "The %s asks to"
#define FU_LEFT_FMT "Says No by itself in %u s"
#define FU_LINES 2u
#define FU_GO_LINES 5u
/* The notice (pmr171_uiapps_glue.c): the title, who asked (FU_WHO_FMT), its lines (what happens
 * next, that a key cancels), the key box and the seconds before it goes ahead. */
#define FU_NOTICE_LINES 3u
#define FU_NOTICE_LEFT_FMT "Goes ahead in %u s"
/* The serial update's save, after the notice: its result, a second on screen before the writer's own */
#define FU_SAVED     "Settings saved"
#define FU_NOT_SAVED "Settings not saved: updating anyway"
/* Back to the stock firmware (UPDATE_BEGIN's stock flag): always the question, never the notice; who asked, and
 * what of OpenPMR's store goes: nothing, all of it (the erase asked for), or the settings and keys alone (a file past
 * sector 9 on a radio that still keeps those in sectors 10-11); when all goes, a page on Yes while the erase runs */
enum { FU_GOES_NOTHING, FU_GOES_ALL, FU_GOES_SETTINGS };
#define FU_STOCK_LINES 4u
#define FU_STOCK_GO_LINES 3u
extern const char fu_stock_title[], fu_stock_yes[], fu_stock_go_title[];
extern const char *const fu_stock_lines[FU_STOCK_LINES], *const fu_stock_keep_lines[FU_STOCK_LINES],
    *const fu_stock_file_lines[FU_STOCK_LINES];
extern const char *const fu_stock_go_lines[FU_STOCK_GO_LINES];
extern const char fu_notice_title[], fu_notice_key[];
extern const char *const fu_notice_link_lines[FU_NOTICE_LINES];
extern const char *const fu_notice_serial_lines[FU_NOTICE_LINES];
extern const char fu_title[], fu_apps_who[], fu_yes[], fu_no[], fu_go_title[];
extern const char *const fu_link_lines[FU_LINES];
extern const char *const fu_apps_lines[FU_LINES];
extern const char *const fu_serial_lines[FU_LINES];   /* the serial update's question (UPDATE_BEGIN): the writer takes over on Yes */
extern const char *const fu_go_lines[FU_GO_LINES];
const char *fu_why_text(uint8_t why);

#endif
