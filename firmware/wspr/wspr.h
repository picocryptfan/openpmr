/* WSPR: type 1, 2 and 3 messages (call, grid, power in dBm), the 162 four-tone
 * symbols, a 16-bit receive window in the mode arena, the band search, the Fano
 * decoder, and the 2-minute slot timing with the beacon's schedule.
 * Host-built and tested; the radio's glue feeds audio and keys nothing itself. */
#ifndef WSPR_H
#define WSPR_H
#include <stddef.h>
#include <stdint.h>
#include "arena.h"

#define WSPR_SYMS      162
#define WSPR_NBITS     81            /* 50 message bits and the 31-bit tail */
#define WSPR_FS        12000         /* audio in, Hz */
#define WSPR_BB_FS     375           /* complex baseband after the 32:1 decimation */
#define WSPR_SYM_LEN   256           /* baseband samples a symbol: 8192/12000 s */
#define WSPR_TONE_HZ   (12000.0f / 8192.0f)  /* tone spacing, 1.4648 Hz */
#define WSPR_CENTER_HZ 1500          /* audio Hz at the band's middle */
#define WSPR_HALF_BW   100           /* searched: the centre +-100 Hz */
#define WSPR_SLOT_MS   120000        /* even UTC minutes */
#define WSPR_START_MS  1000          /* a sender starts 1 s into the slot */
#define WSPR_WIN_MS    114000        /* the receive window, from the even minute */
#define WSPR_WIN_N     (WSPR_WIN_MS / 1000 * WSPR_BB_FS)  /* 42750 samples */
#define WSPR_LATE_MS   1500          /* audio starting later than this skips the slot */
#define WSPR_JUMP_MS   20            /* a time step over this is a jump */
#define WSPR_BACK_MS   500           /* a window goes on when the clock goes back by up to this: its audio has no gap */
#define WSPR_MAX_CAND  32            /* spectral peaks tried a slot */
#define WSPR_FANO_CYC  300           /* Fano cycles allowed a bit in a short try; ten times that in a long one */
#define WSPR_PASSES    3             /* searches of the band, each after what the last read is taken out */
#define WSPR_SLICES    1100           /* calls of wspr_rx_step a slot at most: about 1.15 G instructions on a PC */
#define WSPR_DRIFT_MAX 4             /* Hz over the message, searched either way */
/* wspr_rx_step's work a slice, so no slice runs long (about 3 ms on a PC) */
#define WSPR_SLICE_FFT  12           /* 512-point spectra in the band search */
#define WSPR_SLICE_COLS 110          /* coarse columns (a 32-point spectrum each, half a symbol apart) */
#define WSPR_SLICE_FINE 2            /* fine sync trials, of 48 or 54 a candidate */
#define WSPR_SLICE_FANO 25000u       /* Fano cycles */
#define WSPR_CALL_MAX  10            /* a compound call: prefix/call or call/suffix */
#define WSPR_CALLS_N   32            /* the call hash table's entries */

enum wspr_rc { WSPR_OK = 0, WSPR_BAD_CALL, WSPR_BAD_GRID, WSPR_BAD_POWER, WSPR_NO_ROOM, WSPR_BUSY, WSPR_BAD_SETTING };

/* Encoder. call: 1 to 6 letters and digits with a digit third (after a leading
 * space is added when the second is the digit); grid: AA00 to RR99; dbm: 0 to
 * 60 ending in 0, 3 or 7. Case is ignored. */
enum wspr_rc wspr_pack(const char *call, const char *grid, int dbm, uint8_t data[11]);
enum wspr_rc wspr_encode(const char *call, const char *grid, int dbm, uint8_t sym[WSPR_SYMS]);
void wspr_symbols(const uint8_t data[11], uint8_t sym[WSPR_SYMS]);
/* the four tones in audio Hz for a signal centred on audio_hz: audio_hz + (k - 1.5) * spacing */
void wspr_tones(float audio_hz, float hz[4]);
/* back to text: 0 when the 50 bits are a valid type 1 message */
int wspr_unpack(const uint8_t data[7], char call[7], char grid[5], int *dbm);
extern const uint8_t wspr_sync[WSPR_SYMS];

/* Type 2: a compound call with power, no grid: a prefix of 1 to 3 letters and
 * digits, or a suffix of one letter or digit or two digits 10 to 99, as WSJT-X
 * numbers them. Type 3: the call's 15-bit hash (plain or compound) with a 4- or
 * 6-character grid (AA00AA to RR99XX). */
enum wspr_rc wspr_pack2(const char *call, int dbm, uint8_t data[11]);
enum wspr_rc wspr_pack3(const char *call, const char *grid, int dbm, uint8_t data[11]);
/* Bob Jenkins' lookup3 hashlittle (public domain); the call hash is it with
 * initval 146, the low 15 bits, over the upper-cased call, as WSJT-X does */
uint32_t wspr_lookup3(const void *key, size_t len, uint32_t init);
uint16_t wspr_hash(const char *call);
struct wspr_msg { uint8_t type; int8_t dbm; uint16_t hash; char call[WSPR_CALL_MAX + 1], grid[7]; };
/* any type: 1, 2 or 3, or -1. Type 2 has no grid; type 3 no call, only its hash. */
int wspr_unpack_msg(const uint8_t data[7], struct wspr_msg *m);

/* Calls heard, by hash, to name type 3 senders: WSPR_CALLS_N entries, a hash
 * already there updated, else the oldest entry replaced (418 B). */
struct wspr_calls { uint16_t hash[WSPR_CALLS_N]; char call[WSPR_CALLS_N][WSPR_CALL_MAX + 1]; uint8_t next; };
void wspr_calls_add(struct wspr_calls *t, const char *call);
const char *wspr_calls_find(const struct wspr_calls *t, uint16_t hash);

/* The beacon's messages: a plain call with a 4-character grid sends type 1 each
 * time; with a 6-character grid, type 1 (its first 4) and type 3 in turn; a
 * compound call, type 2 and type 3 in turn. A refused setting keeps the last. */
struct wspr_bmsg { uint8_t data[2][11]; uint8_t n, next; };
enum wspr_rc wspr_bmsg_set(struct wspr_bmsg *b, const char *call, const char *grid, int dbm);
const uint8_t *wspr_bmsg_next(struct wspr_bmsg *b);   /* this slot's message; NULL when unset */

/* Fano sequential decoder for the K=32, r=1/2 code. soft: 162 deinterleaved
 * symbols, 128 = no idea, above = a one. 0 on success, the 81 bits in data. */
int wspr_fano(const uint8_t *soft, uint8_t data[11], void *work, uint32_t max_cycles, uint32_t *cycles);
#define WSPR_FANO_WORK (WSPR_NBITS + 1) * 40u
/* the same decode in pieces: start, then run up to n more cycles a call (1 decoded, 0 not yet,
 * -1 past max_cycles), then the bits */
struct wspr_fano_st { int32_t np, t; uint32_t i; };
void wspr_fano_start(const uint8_t *soft, void *work, struct wspr_fano_st *s);
int wspr_fano_run(void *work, struct wspr_fano_st *s, uint32_t n, uint32_t max_cycles);
void wspr_fano_bits(const void *work, uint8_t data[11]);

/* Receive. */
enum { WSPR_EV_NONE = 0, WSPR_EV_FULL = 1 };
enum { WSPR_RX_IDLE = 0, WSPR_RX_REC, WSPR_RX_FULL };

struct wspr_hit {
    char call[WSPR_CALL_MAX + 3], grid[7];   /* type 3: the call in <>, <...> when not heard */
    int8_t dbm, snr;          /* snr in 2500 Hz, dB */
    uint8_t type;             /* 1, 2 or 3 */
    float hz;                 /* audio Hz, the tones' centre at the middle symbol */
    float dt;                 /* s, from the even minute plus 1 s */
    float drift;              /* Hz over the message */
};

struct wspr_rx {
    struct arena *a;
    int16_t *iq;              /* WSPR_WIN_N complex samples, I then Q */
    float *work;              /* the decode's scratch, the rest of the take */
    uint32_t n;               /* samples so far */
    uint8_t state;
    int64_t win_ms;           /* the window's even minute, UTC ms */
    int64_t next_ms;          /* UTC of the next sample expected */
    uint32_t ph;              /* 12 kHz sample count: the mixer's phase and the decimators' */
    float h1[2][48], h2[2][64];       /* stage histories, I and Q */
    float c1[48], c2[64];             /* the two low-pass filters */
    float gain;               /* baseband to int16, 32768 by default */
    uint32_t cand, fano_ok;   /* last decode: candidates tried, Fano successes */
    uint8_t passes;           /* 3 by default: decoded signals taken out, then searched again */
    /* speed settings, set at open to the defaults below; a value out of range counts as the default's bound */
    uint8_t cand_max;         /* candidates tried a pass, 1 to WSPR_MAX_CAND (0: WSPR_MAX_CAND) */
    uint8_t drift_max;        /* the coarse drift search, whole Hz either way, 0 to WSPR_DRIFT_MAX */
    uint16_t fano_cyc;        /* Fano cycles allowed a bit in a short try (0: WSPR_FANO_CYC) */
    uint16_t slices;          /* wspr_rx_step calls a slot may take; what is read by then is the list */
    uint16_t spent;           /* those it took so far; set to slices, the decode ends at the next call */
    uint8_t stage, pass;      /* wspr_rx_step's place: 0 the tables next, 1 a pass's peaks, 2 a candidate */
    uint8_t deep;             /* the last search: every try at a candidate, not the first few */
    int16_t c, nc, nh, fresh;
    uint16_t col;             /* the spectra or coarse columns done so far */
    struct {                  /* the candidate's place: 0 coarse, 1 drift, 2 fine, 3 soft, 4 Fano, 5 the hit */
        uint8_t ph, probe, ntry;
        int8_t dof;           /* the blocks: their offset (lag mod 16), -1 none yet */
        float f0, dr, bf, bdr, bs;
        float b0, bb;         /* how far its drift turns back, Hz: by the coarse search, the best */
        float rf, rdr;        /* the blocks' reference frequency and drift */
        int32_t lag, bl, rl;  /* rl: the blocks' reference lag */
        struct wspr_fano_st fano;
    } q;
    float pk[WSPR_MAX_CAND];  /* the first search's peaks, audio Hz, read or not: what a beacon's tone keeps clear of */
    uint8_t npk;
    uint32_t most[4];         /* last decode, the most in one slice: spectra, coarse columns, fine trials, Fano cycles */
    struct wspr_calls calls;  /* filled from type 1 and 2, cleared at open */
};

/* the arena bytes a receiver takes */
size_t wspr_rx_bytes(void);
/* claim the arena (ARENA_WSPR) and take the window and the scratch */
enum wspr_rc wspr_rx_open(struct wspr_rx *r, struct arena *a);
void wspr_rx_close(struct wspr_rx *r);
/* 12 kHz audio, utc_ms the first sample's time. WSPR_EV_FULL when the window is full. */
int wspr_rx_feed(struct wspr_rx *r, const float *x, uint32_t n, int64_t utc_ms);
/* decode a full window; hits sorted by frequency, the count returned. Then waits for the next. */
int wspr_rx_decode(struct wspr_rx *r, struct wspr_hit *hits, int max);
/* the same decode a slice at a time, so a main loop keeps running: the tables, or a part
 * of a pass's spectra or of one candidate, as the WSPR_SLICE_ counts allow. -1 while under way, then the hit count as
 * wspr_rx_decode returns it; the same hits and max each call. */
int wspr_rx_step(struct wspr_rx *r, struct wspr_hit *hits, int max);

/* Slots and the beacon. */
/* the start of the slot at or after utc_ms: an even minute plus 1 s */
int64_t wspr_next_start(int64_t utc_ms);
/* UTC now from fx_clock's offset (GPS, link or set time) */
int64_t wspr_utc(int64_t local_ms, int64_t offset_ms);
uint32_t wspr_slot_index(int64_t utc_ms);   /* even minutes since the epoch */

/* Beacon settings (values only, no menu rows yet). every: send in one slot of
 * every N (1 to 30); 0 hands it to share: the percent of slots, picked at
 * random per slot as WSJT-X does. Both 0: off, the default. */
#define WSPR_EVERY_MAX 30
struct wspr_beacon { uint8_t every, share; uint32_t seed; };
enum wspr_rc wspr_beacon_set(struct wspr_beacon *b, uint8_t every, uint8_t share);
/* 1 when the beacon sends in this slot */
int wspr_beacon_due(const struct wspr_beacon *b, uint32_t slot_index);

/* the slot engine: WSPR_SLOT_RX at each even minute (the receive window opens),
 * WSPR_SLOT_TX at the even minute plus 1 s when the beacon is due */
enum { WSPR_SLOT_NONE = 0, WSPR_SLOT_RX = 1, WSPR_SLOT_TX = 2 };
struct wspr_slot { int64_t last_ms; uint8_t started; };
int wspr_slot_poll(struct wspr_slot *s, const struct wspr_beacon *b, int64_t utc_ms);
#endif
