/* what pmr171_rxsql_glue.c takes from the board: test_rxsql_glue.c defines it */
#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
typedef struct { int band_mode; } BandInfo;
extern struct ts_s { uint8_t txrx_mode, dmod_mode, fm_sql_threshold; uint16_t filter_path; const BandInfo *band; } ts;
