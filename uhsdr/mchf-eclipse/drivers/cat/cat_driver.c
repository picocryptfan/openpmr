/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
 **                                                                                 **
 **                               mcHF QRP Transceiver                              **
 **                             K Atanassov - M0NKA 2014                            **
 **                                                                                 **
 **---------------------------------------------------------------------------------**
 **                                                                                 **
 **  File name:                                                                     **
 **  Description:                                                                   **
 **  Last Modified:                                                                 **
 **  Licence:		GNU GPLv3                                                      **
 ************************************************************************************/

// Common
#include "uhsdr_board.h"
#include "cat_driver.h"
#include "usb_device.h"
#include "usbd_cdc_if.h"

#include <stdio.h>
#include "audio_driver.h"
#include "radio_management.h"
#include "config_storage.h"
#include "ui_configuration.h"   // later-store: UiConfiguration_ReadInUse
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
#include "pmr171_cwtext_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_chanui_glue.h"   // review-251b R2: a CAT frequency names no channel
#include "pmr171_modekey_glue.h"  // sb-pick: a side the program names is held
#else
#define Pmr171PttStop_ProgramOff() ((void)0)
#endif

uint8_t limit_4bits(uint32_t in)
{
    return in > 15 ? 15 : in;
}
// CAT driver internal structure
typedef struct CatDriver
{
    bool    cat_ptt_active;
    CatInterfaceState state;
    CatInterfaceProtocol protocol;
    uint32_t lastbufferadd_time;

} CatDriver;

// CAT driver state
CatDriver                  cat_driver;


#if defined(PMR171_CAT) && defined(PMR171_BOARD)
void Pmr171Cat_Ft817Released(void); // pmr171_cat_glue.c
#define CAT_PTT_RELEASED() Pmr171Cat_Ft817Released() // after CatDriver_CatEnableTX(false) for a PTT let go
#else
#define CAT_PTT_RELEASED() ((void)0)
#endif
static void CatDriver_CatEnableTX(bool enable)
{
    if (enable)
    {
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
        if (cat_driver.cat_ptt_active == false)
        {
            Pmr171Ptt_LinkPress(); // fix-368-2: the FT-817 command's PTT, or RTS's, stops any automatic send first, as CAT's own does
        }
#endif
        if(RadioManagement_IsTxDisabled() == false)
        {
            cat_driver.cat_ptt_active = RadioManagement_Request_TxOnCat(); // a refused key-up holds nothing
        }
    }
    else
    {
        cat_driver.cat_ptt_active = false;
#ifdef PMR171_BOARD
        RadioManagement_Request_TxOffCmd();
#else
        RadioManagement_Request_TxOff();
#endif
    }
}


/**
 * @brief returns true if the current TX state has been initiated by a CAT PTT command
 */
bool CatDriver_CatPttActive()
{
    return cat_driver.cat_ptt_active;
}

bool CatDriver_CWKeyPressed()
{
    return cdcvcp_ctrllines.dtr != 0;
}

#ifdef PMR171_BOARD
extern _Bool rtsrule_ptt(_Bool enabled, _Bool keyed);   /* rtsrule.h; its <stdbool.h> must not come after uhsdr_types.h here */
#endif
bool CatDriver_PTTKeyPressed()
{
#ifdef PMR171_BOARD
    return rtsrule_ptt(ts.enable_ptt_rts, cdcvcp_ctrllines.rts != 0); // dead-settings: off by default, the RTS rule's key
#else
    return ts.enable_ptt_rts? (cdcvcp_ctrllines.rts != 0) : false;
#endif
}

bool CatDriver_PTTKeyChangedState()
{
    static bool ptt_key_last_state;

    bool curval = CatDriver_PTTKeyPressed();
    bool retval = ptt_key_last_state != curval;
    ptt_key_last_state = curval;

    return retval;
}


CatInterfaceState CatDriver_GetInterfaceState()
{
    return hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED?CAT_CONNECTED:CAT_DISCONNECTED;
}


#define CAT_BUFFER_SIZE 512   // usb-rx-flow: the commands of a held main loop, and room for a whole USB packet
__IO uint8_t cat_buffer[CAT_BUFFER_SIZE];
#ifdef PMR171_DEV_PEEK
#include "../pmr171/pmr171_devpeek_glue.h"
DPK_NO(cat_buffer);   /* PEEK never reads it, nor the clone's buffers: the link's bytes, a KEY_SET's when its start was lost */
#endif
__IO int32_t cat_head = 0;
__IO int32_t cat_tail = 0;

static uint32_t CatDriver_InterfaceBufferHasData()
{
    int32_t len = cat_head - cat_tail;
    return len < 0?len+CAT_BUFFER_SIZE:len;
}



static int cat_buffer_remove(uint8_t* c_ptr)
{
	int ret = 0;

    if (cat_head != cat_tail)
    {
        int c = cat_buffer[cat_tail];
        cat_tail = (cat_tail + 1) % CAT_BUFFER_SIZE;
        *c_ptr = (uint8_t)c;
        ret++;
    }
    return ret;
}

/* no room left in the buffer returns 0 */
int CatDriver_InterfaceBufferAddData(uint8_t c)
{
	int ret = 0;
    int32_t next_head = (cat_head + 1) % CAT_BUFFER_SIZE;

    if (next_head != cat_tail)
    {
        /* there is room */
        cat_buffer[cat_head] = c;
        cat_head = next_head;
        cat_driver.lastbufferadd_time = ts.sysclock;
        ret ++;
    }
    return ret;
}

static void cat_buffer_reset()
{
    cat_tail = cat_head;
}

#define CAT_DRIVER_TIMEOUT 30
// defined in increments of 10ms, needs to be longer than the longest running operation
// the mcHF can do. It seems band switching is taking longest time.
// According to the FT817 manual, timeout is 200ms, so we use that plus a little extra and it seems to work

/**
 * Synchronize CAT data and CAT decoder mechanism.
 * As there is a chance that buffers have received erroneous data
 * at least at startup or if the external program stops without completely sending the
 * request data, we expire old data in the request data buffer.
 *
 * usb-rx-flow: once commands are taken, only a cut command's bytes (under 5) can be old data: whole
 * commands older than the timeout are there because the main loop was held (a settings save), and
 * dropping them lost a PTT off without a word.
 */
#ifdef PMR171_CAT
bool Ft817Cat_PttLate(void);        // pmr171_ft817.c: this PTT on came too late to key (fix-376)
#endif
static void cat_driver_sync_data( void)
{
    uint32_t bufsz = CatDriver_InterfaceBufferHasData();
    // we now know how much data is available
    // this MUST BE DONE BEFORE find out how old the data is
    // otherwise a race condition  can occur and we throw away new data.

    if (bufsz && bufsz < 5)
    {
        if ( ts.sysclock - CAT_DRIVER_TIMEOUT > cat_driver.lastbufferadd_time)
        {
            // if we are here the first bufsz bytes are older than 200ms
            // if in the meantime new bytes arrive, no problem, we keep them
            // since we remove the first bufsz "old data" bytes only from
            // the front of the buffer
            while(bufsz)
            {
                uint8_t c;
                cat_buffer_remove(&c);
                bufsz--;
            }
        }
    }
}

static uint8_t CatDriver_InterfaceBufferGetData(uint8_t* Buf,uint32_t Len)
{
    uint8_t res = 0;
    if (CatDriver_InterfaceBufferHasData() >= Len)
    {
        for  (int i = 0; i < Len; i++)
        {
            cat_buffer_remove(&Buf[i]);
        }
        res = 1;
    }
    return res;
}


static uint8_t CatDriver_InterfaceBufferPutData(uint8_t* Buf,uint32_t Len)
{
    uint8_t res = 0;
    if (CatDriver_GetInterfaceState() == CAT_CONNECTED && Len > 0)
    {
        ;
        res = CDC_Transmit_FS(Buf,Len) == USBD_OK;
    }
    return res;
}


typedef enum {
    CAT_INIT = 0,
    CAT_CAT
} ft817_cat_st;


struct FT817
{
    uint8_t req[5];
    ft817_cat_st state;
// #define DEBUG_FT817
#ifdef DEBUG_FT817
#define FT817_MAX_CMD 100
    uint8_t reqs[FT817_MAX_CMD*5];
    uint32_t cmd_cntr;
#endif
};

#include "ui_driver.h"
#include "uhsdr_board.h"

// FT817 Emulation
#if 0
// list of commands supported by hamlib
static const yaesu_cmd_set_t ncmd[] =
{
    { 1, { 0x00, 0x00, 0x00, 0x00, 0x00 } }, /* lock on */
    { 1, { 0x00, 0x00, 0x00, 0x00, 0x80 } }, /* lock off */
    +{ 1, { 0x00, 0x00, 0x00, 0x00, 0x08 } }, /* ptt on */
    +{ 1, { 0x00, 0x00, 0x00, 0x00, 0x88 } }, /* ptt off */
    +{ 0, { 0x00, 0x00, 0x00, 0x00, 0x01 } }, /* set freq */
    +{ 1, { 0x00, 0x00, 0x00, 0x00, 0x07 } }, /* mode set main LSB */
    +{ 1, { 0x01, 0x00, 0x00, 0x00, 0x07 } }, /* mode set main USB */
    +{ 1, { 0x02, 0x00, 0x00, 0x00, 0x07 } }, /* mode set main CW */
    +{ 1, { 0x03, 0x00, 0x00, 0x00, 0x07 } }, /* mode set main CWR */
    +{ 1, { 0x04, 0x00, 0x00, 0x00, 0x07 } }, /* mode set main AM */
    +{ 1, { 0x08, 0x00, 0x00, 0x00, 0x07 } }, /* mode set main FM */
    +{ 1, { 0x88, 0x00, 0x00, 0x00, 0x07 } }, /* mode set main FM-N */
    +{ 1, { 0x0a, 0x00, 0x00, 0x00, 0x07 } }, /* mode set main DIG */
    +{ 1, { 0x0c, 0x00, 0x00, 0x00, 0x07 } }, /* mode set main PKT */
    { 1, { 0x00, 0x00, 0x00, 0x00, 0x05 } }, /* clar on */
    { 1, { 0x00, 0x00, 0x00, 0x00, 0x85 } }, /* clar off */
    { 0, { 0x00, 0x00, 0x00, 0x00, 0xf5 } }, /* set clar freq */
    +{ 1, { 0x00, 0x00, 0x00, 0x00, 0x81 } }, /* toggle vfo a/b */
    +{ 1, { 0x00, 0x00, 0x00, 0x00, 0x02 } }, /* split on */
    +{ 1, { 0x00, 0x00, 0x00, 0x00, 0x82 } }, /* split off */
    { 1, { 0x09, 0x00, 0x00, 0x00, 0x09 } }, /* set RPT shift MINUS */
    { 1, { 0x49, 0x00, 0x00, 0x00, 0x09 } }, /* set RPT shift PLUS */
    { 1, { 0x89, 0x00, 0x00, 0x00, 0x09 } }, /* set RPT shift SIMPLEX */
    { 0, { 0x00, 0x00, 0x00, 0x00, 0xf9 } }, /* set RPT offset freq */
    { 1, { 0x0a, 0x00, 0x00, 0x00, 0x0a } }, /* set DCS on */
    { 1, { 0x2a, 0x00, 0x00, 0x00, 0x0a } }, /* set CTCSS on */
    { 1, { 0x4a, 0x00, 0x00, 0x00, 0x0a } }, /* set CTCSS encoder on */
    { 1, { 0x8a, 0x00, 0x00, 0x00, 0x0a } }, /* set CTCSS/DCS off */
    { 0, { 0x00, 0x00, 0x00, 0x00, 0x0b } }, /* set CTCSS tone */
    { 0, { 0x00, 0x00, 0x00, 0x00, 0x0c } }, /* set DCS code */
    +{ 1, { 0x00, 0x00, 0x00, 0x00, 0xe7 } }, /* get RX status  */
    +{ 1, { 0x00, 0x00, 0x00, 0x00, 0xf7 } }, /* get TX status  */
    { 1, { 0x00, 0x00, 0x00, 0x00, 0x03 } }, /* get FREQ and MODE status */
    { 1, { 0x00, 0x00, 0x00, 0x00, 0x00 } }, /* pwr wakeup sequence */
    +{ 1, { 0x00, 0x00, 0x00, 0x00, 0x0f } }, /* pwr on */
    { 1, { 0x00, 0x00, 0x00, 0x00, 0x8f } }, /* pwr off */
    ?{ 0, { 0x00, 0x00, 0x00, 0x00, 0xbb } }, /* eeprom read */
}




#endif

typedef enum {
    FT817EE_INVALID = 0,
    FT817EE_DATA,
    FT817EE_FUNC,
    FT817EE_STOP
} ft817_ee_entry_t;

typedef struct {
    ft817_ee_entry_t type;
    uint16_t start;
    uint16_t end;
    union {
    bool (*funcPtr)(bool read, uint16_t addr, uint8_t* data_p);
    uint8_t value;
    } content;
} ft817_eeprom_emul_t;


// here we defined the eeprom emulation
// for some tools we may want to support either reading a fixed value
// or even reading/writing actual information from/to mcHF
// all other addresses will indicate failure

bool CatDriver_Ft817_EEPROM_RW_Func(bool readEEPROM, uint16_t addr, uint8_t* data_p)
{
    bool retval = false;
    if (readEEPROM == false)
    {
        switch(addr)
        {

        case 0x55:
        {
            uint8_t vfo_selection = data_p[0] & 0x81;
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            if (Pmr171PttStop_OnAir())
            {
                break;
            }
#endif
            if (
                    (vfo_selection == 0x81 && is_vfo_b() == false)
                    ||
                    (vfo_selection == 0x80 && is_vfo_b() == true)
            )
            {
                // we have to switch active vfo
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
                Pmr171ModeKey_Prog(1);    // sb-pick: a side the program named stays
#endif
                UiAction_ToggleVfoAB();
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
                Pmr171ModeKey_Prog(0);
#endif
                retval = true;
            }
            break;
        }
        }
    }
    else
    {
        switch(addr)
        {
        /*
        HRD:
        case 0x56:

        case 0x57:
        case 0x58:

        case 0x5F:
        case 0x60:

        case 0x80

        case 0x7B:
         */
        case 0x55:
            // Used by: HRD
            // Bit 0: 0 -> VFO A, 1 -> VFO B
            // Bit 5: 0 -> Memory, 1 -> MTUNE
            // Bit 6: Unknown
            // Bit 7: 0 -> Memory Mode, 1 -> VFO
            *data_p = is_vfo_b()? 0x81:0x80;

            // TODO: If memmode gets implmented, we need more complex handling here
            retval = true;
            break;
        case 0x65:
            // lower bits not relevant bits 5-7
            // 000 -> RTTY
            // 001 -> PSK31-L
            // 010 -> PSK31-U
            // 011 -> USER-L
            // 100 -> USER-U
            // we always report USER-U/USER-L independent from currently selected digital mode
            // on the UHSDR TRX
            *data_p = RadioManagement_LSBActive(DEMOD_DIGI) ? 0b01100000 : 0b10000000;
            retval = true;
            break;
        case 0x79:
        {
            // Used by: HRD
            // Bit 0 - 1: TX Power 00 - Hi -> 11: L1 (lowest)
            // Bit 2: Unknown
            // Bit 3: PRI On?
            // Bit 4: DW On?
            // Bit 5-6: Scan Mode: 00 No, 10 Scan Up, 11 Scan Down
            // Bit 7: ART On?
            uint8_t powerlevel = 0;
            switch (ts.power_level)
            {
            case PA_LEVEL_MINIMAL:
                powerlevel = 3;
                break;
            case PA_LEVEL_LOW:
                powerlevel = 2;
                break;
            case PA_LEVEL_MEDIUM:
                powerlevel = 1;
                break;
            default:
                // we report 5W and FULL as High
                // TODO: or shall we merge two other power settings?
                powerlevel = 0;
                break;
            }
            *data_p = powerlevel;
            retval = true;
            break;
        }
        case 0x7A:
        {
            // Used by: HRD, N1MM
            // Bit 0 - 5: Antenna Select   HF/6m/FM Broadcast/Airband/2m/70cm
            // Bit 6: Unknown
            // Bit 7 indicates split mode
            *data_p = is_splitmode() ? 0x80:00;
            retval = true;
            break;
        }
        }
    }
    return retval;
}


// WSJT-X: Wants to read from 0x64, no write
static const ft817_eeprom_emul_t ft817_eeprom[] =
{
        { .type = FT817EE_DATA,     .start = 0,     .end = 3,       .content.value = 0      }, // checksum
        { .type = FT817EE_DATA,     .start = 4,     .end = 4,       .content.value = 0xD8   }, // radio config
        { .type = FT817EE_DATA,     .start = 5,     .end = 5,       .content.value = 0xBF   }, // radio config
        { .type = FT817EE_DATA,     .start = 0x54,  .end = 0x54,    .content.value = 0xFF }, // this is just to make HAMLIB happy when reading 0x55 by requesting 0x54
		// (and ignoring this value). This might break things if an application really wants to read a useful value from 0x54 
	
        { .type = FT817EE_FUNC,     .start = 0x55,  .end = 0x55,    .content.funcPtr = CatDriver_Ft817_EEPROM_RW_Func }, // VOX Delay and other stuff, fixed value, required by WSJT-X
        { .type = FT817EE_DATA,     .start = 0x64,  .end = 0x64,    .content.value = 0x00 }, // VOX Delay and other stuff, fixed value, required by WSJT-X
        { .type = FT817EE_FUNC,     .start = 0x65,  .end = 0x65,    .content.funcPtr = CatDriver_Ft817_EEPROM_RW_Func }, // APO and Dig Mode setting, fixed value, required by WSJT-X
        { .type = FT817EE_FUNC,     .start = 0x79,  .end = 0x79,    .content.funcPtr = CatDriver_Ft817_EEPROM_RW_Func }, // VOX Delay and other stuff, fixed value, required by WSJT-X
        { .type = FT817EE_FUNC,     .start = 0x7A,  .end = 0x7A,    .content.funcPtr = CatDriver_Ft817_EEPROM_RW_Func }, // VOX Delay and other stuff, fixed value, required by WSJT-X
        { .type = FT817EE_DATA,     .start = 0x7B,  .end = 0x7B,    .content.value = 0x00 }, // Chg related, not supported

        { .type = FT817EE_STOP }
};

static bool CatDriver_Ft817_EEPROM_Write(uint16_t addr,uint8_t* data_p)
{
    bool retval = false;

    for(int idx = 0; ft817_eeprom[idx].type != FT817EE_STOP && addr >= ft817_eeprom[idx].start;idx++)
    {
        if (ft817_eeprom[idx].start <= addr && addr <= ft817_eeprom[idx].end)
        {
            switch(ft817_eeprom[idx].type)
            {
            case FT817EE_FUNC:
                retval = (*ft817_eeprom[idx].content.funcPtr)(false, addr,data_p);
                break;
            default:
                break;
            }
            break;
        }
    }

    return retval;
}

static bool CatDriver_Ft817_EEPROM_Read(uint16_t addr,uint8_t* data_p)
{
    bool retval = false;

    for(int idx = 0; ft817_eeprom[idx].type != FT817EE_STOP && addr >= ft817_eeprom[idx].start;idx++)
    {
        if (ft817_eeprom[idx].start <= addr && addr <= ft817_eeprom[idx].end)
        {
            switch(ft817_eeprom[idx].type)
            {
            case FT817EE_DATA:
                *data_p = ft817_eeprom[idx].content.value;
                retval = true;
                break;
            case FT817EE_FUNC:
                retval = (*ft817_eeprom[idx].content.funcPtr)(true, addr,data_p);
                break;
            default:
                break;
            }

            break;
        }
    }

    return retval;
}


typedef enum
{
    FT817_SET_FREQ      = 0x01,
    FT817_GET_FREQ      = 0x03,
    FT817_SPLIT_ON      = 0x02,
    FT817_SPLIT_OFF     = 0x82,
    FT817_PTT_ON        = 0x08,
    FT817_PTT_OFF       = 0x88,
    FT817_MODE_SET      = 0x07,
    FT817_PWR_ON        = 0x0f,
    FT817_TOGGLE_VFO    = 0x81,
    FT817_A7            = 0xa7,
    FT817_EEPROM_READ   = 0xbb,
    FT817_EEPROM_WRITE  = 0xbc,
    FT817_READ_TX_STATE = 0xbd,
    FT817_READ_RX_STATE = 0xe7,
    FT817_PTT_STATE     = 0xf7,
    FT817_NOOP          = 0xff,

    UHSDR_ID            = 0x42, // this command is not known to the FT817 so we can use this to identify a UHSDR
} Ft817_CatCmd_t;

struct FT817 ft817;


// The PTT on command (fix-376): one that waited too long is answered as any and doesn't key.
static void CatDriver_PttOnCommand(void)
{
#ifdef PMR171_CAT
    if (Ft817Cat_PttLate())
    {
        return;
    }
#endif
    CatDriver_CatEnableTX(true);
}

static void CatDriver_HandleCommands()
{
    uint8_t bc = 0;
    uint8_t resp[32];

    cat_driver_sync_data();

    while (CatDriver_InterfaceBufferGetData(ft817.req,5))
    {
#ifdef DEBUG_FT817
        int debug_idx;
        for (debug_idx = 0; debug_idx < 5 && ft817.cmd_cntr < FT817_MAX_CMD; debug_idx++ )
        {
            ft817.reqs[ft817.cmd_cntr*5+debug_idx] = ft817.req[debug_idx];
        }
        ft817.cmd_cntr++;
#endif

        switch((Ft817_CatCmd_t)ft817.req[4])
        {
        case FT817_SET_FREQ:
        {
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            if (Pmr171PttStop_OnAir())
            {
                resp[0] = 0xFF; // fix-368-4: NACK, as the mode's: not while TX or a carrier is up
                bc = 1;
                break;
            }
#endif
            ulong f = 0;
            ulong fdelta;

            if(ts.xlat == 0)
            {
                fdelta = (ts.tx_audio_source == TX_AUDIO_DIGIQ)?AudioDriver_GetTranslateFreq():0;
                // If we are in DIGITAL IQ Output mode, use real tune frequency frequency instead
                // translated RX frequency
            }
            else
            {
                fdelta = 0;
            }

            int fidx;
            for (fidx = 0; fidx < 4; fidx++)
            {
                f *= 100;
                f +=  (ft817.req[fidx] >> 4) * 10 + (ft817.req[fidx] & 0x0f);
            }
            f *= 10;
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            (void)Pmr171ChanUi_RemoteSet(f - fdelta); // scan-remote-stop: a running scan ends
            Pmr171ChanUi_FreqMoved(df.tune_new, f - fdelta); // review-251b R2
#endif
            df.tune_new = f - fdelta;
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            Pmr171ChanUi_RemoteApply();
#endif

            resp[0] = 0;
            bc = 1;
            if(ts.flags1 & FLAGS1_CAT_IN_SANDBOX)           // if running in sandbox store active band
            {
                ts.cat_band_index = ts.band->band_mode;
            }
        }
        break;

        case FT817_GET_FREQ:
        {
            ulong fdelta;

            if(ts.xlat == 0)
            {
                fdelta = (ts.tx_audio_source == TX_AUDIO_DIGIQ)?AudioDriver_GetTranslateFreq():0;
                // If we are in DIGITAL IQ Output mode, send real tune frequency frequency instead
                // translated RX frequency
            }
            else
            {
                fdelta = 0;
            }

            ulong f = (df.tune_new + fdelta  + 5)/ 10;
            ulong fbcd = 0;
            int fidx;
            for (fidx = 0; fidx < 8; fidx++)
            {
                fbcd >>= 4;
                fbcd |= (f % 10) << 28;
                f = f / 10;
            }

            resp[0] = (uint8_t)(fbcd >> 24);
            resp[1] = (uint8_t)(fbcd >> 16);
            resp[2] = (uint8_t)(fbcd >> 8);
            resp[3] = (uint8_t)fbcd;
        }
        switch(ts.dmod_mode)
        {
        case DEMOD_LSB:
            resp[4] = 0;
            break;
        case DEMOD_USB:
            resp[4] = 1;
            break;
        case DEMOD_CW:
#ifdef PMR171_BOARD
            resp[4] = 2;    // PMR-171: CW has no side, so CW always reads as CW (cw-r-cat)
#else
            resp[4] = 2 + (ts.cw_lsb==true?1:0);
#endif
            break;
            // return 3 if CW in LSB aka CW-R
        case DEMOD_SAM:
        case DEMOD_AM:
            resp[4] = 4;
            break;
        case DEMOD_FM:
            resp[4] = 8;
            break;
        default:
            resp[4] = 1;
        }
        bc = 5;
        break;
        case FT817_MODE_SET:
        {
            resp[0] = 0; // ACK
            bc = 1;
#ifdef PMR171_BOARD
            if (ts.txrx_mode == TRX_MODE_TX
#ifdef PMR171_CAT
                    || Pmr171PttStop_OnAir()
#endif
               )
            {
                // cat-mode-keyed: no mode change while keyed, as stock CAT, the link, Bluetooth, the Mode key and the menu
                // (a keyed USB to AM skipped the AM power cap, to FM widened past the TX range check, to CW moved the LO)
                resp[0] = 0xFF; // NACK
                break;
            }
#endif

            uint8_t new_mode = ts.dmod_mode;
            bool new_cwlsb = ts.cw_lsb;
            uint32_t new_fmdev5khz = RadioManagement_FmDevIs5khz();
            switch (ft817.req[0])
            {
            case 0: // LSB
                new_mode = DEMOD_LSB;
                break;
            case 1: // USB
                new_mode = DEMOD_USB;
                break;
            case 2: // CW
                new_cwlsb = false;
                new_mode = DEMOD_CW;
                break;
            case 3: // CW-R
#ifdef PMR171_BOARD
                new_cwlsb = false;  // PMR-171: CW has no side, CW-R is taken as CW (cw-r-cat)
#else
                new_cwlsb = true;
#endif
                new_mode = DEMOD_CW;
                break;
            case 4: // AM
                new_mode = DEMOD_AM;
                break;
            case 8: // FM
                new_fmdev5khz = true;
                new_mode = DEMOD_FM;
                break;
            case 0x88: // FM-N
                new_fmdev5khz = false;
                new_mode = DEMOD_FM;
                break;
            case 0x0a: // DIG - SSB, side band controlled by some menu configuration in ft817, we use USB here
                new_mode = DEMOD_USB;
                break;
            case 0x0c: // PKT - FM, 9k6
                new_mode = DEMOD_FM;
                break;
            default:
                resp[0] = 0xFF; // NACK
            }
#ifdef PMR171_BOARD
            if (resp[0] == 0)
            {
                (void)Pmr171ChanUi_RemoteSet(PMR171_REMOTE_MODE); // scan-remote-stop: a running scan ends; a NACK ends none
            }
#endif
            if  (new_mode != ts.dmod_mode || new_cwlsb != ts.cw_lsb || new_fmdev5khz != RadioManagement_FmDevIs5khz() )
            {
                if(ts.flags1 & FLAGS1_CAT_IN_SANDBOX)           // if running in sandbox store active band
                {
                    ts.cat_band_index = ts.band->band_mode;
                }
                RadioManagement_FmDevSet5khz(new_fmdev5khz);
                ts.cw_lsb = new_cwlsb;
                RadioManagement_SetDemodMode(new_mode);
                UiDriver_UpdateDisplayAfterParamChange();
            }
#ifdef PMR171_BOARD
            if (resp[0] == 0 && (new_mode == DEMOD_LSB || new_mode == DEMOD_USB))
            {
                Pmr171ModeKey_ProgSide(); // sb-pick: as CAT's mode set, the side in use already too
            }
#endif
        }
        break;
        case FT817_PTT_ON:
            resp[0] = cat_driver.cat_ptt_active?0xF0:0x00;
            /* 0xF0 if PTT was already on */

            CatDriver_PttOnCommand();

            bc = 1;
            break;
        case FT817_PWR_ON:
            resp[0] = 0;
            bc = 1;
            break;
        case FT817_TOGGLE_VFO:
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            if (Pmr171PttStop_OnAir())
            {
                resp[0] = 0xFF; // fix-368-4: NACK, as the mode's: not while TX or a carrier is up
                bc = 1;
                break;
            }
            Pmr171ModeKey_Prog(1);    // sb-pick: a side the program named stays
#endif
            UiAction_ToggleVfoAB();
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            Pmr171ModeKey_Prog(0);
#endif
            resp[0] = 0;
            bc = 1;
            break;
        case FT817_SPLIT_ON:
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            if (Pmr171PttStop_OnAir())
            {
                resp[0] = 0xFF; // fix-368-4: NACK, as the mode's: not while TX or a carrier is up
                bc = 1;
                break;
            }
#endif
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            Pmr171ChanUi_RemoteWill(PMR171_RK_SPLIT, 1); // fix-374-2: a running scan ends first
#endif
            UiDriver_SetSplitMode(true);
            resp[0] = 0;
            bc = 1;
            break;
        case FT817_SPLIT_OFF:
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            if (Pmr171PttStop_OnAir())
            {
                resp[0] = 0xFF; // fix-368-4: NACK, as the mode's: not while TX or a carrier is up
                bc = 1;
                break;
            }
#endif
#if defined(PMR171_CAT) && defined(PMR171_BOARD)
            Pmr171ChanUi_RemoteWill(PMR171_RK_SPLIT, 0); // fix-374-2: a running scan ends first
#endif
            UiDriver_SetSplitMode(false);
            resp[0] = 0;
            bc = 1;
            break;
        case FT817_PTT_OFF:
            resp[0] = cat_driver.cat_ptt_active?0x00:0xF0; /* 0xF0 if PTT was already off */
            bc = 1;
            CatDriver_CatEnableTX(false);
            CAT_PTT_RELEASED();
            break;
        case FT817_A7: /* A7 */
            resp[0]=0xA7;
            resp[1]=0x02;
            resp[2]=0x00;
            resp[3]=0x04;
            resp[4]=0x67;
            resp[5]=0xD8;
            resp[6]=0xBF;
            resp[7]=0xD8;
            resp[8]=0xBF;
            bc = 9;
            break;
        case FT817_EEPROM_READ:
            // with a full simulation, we would return from 0 to 0x1925 two bytes: data@addr + data@(addr+1)
            // and above 0x1925 only 1 byte. So we call our function and see what it returns.
        {
            resp[0] = 0;
            resp[1] = 0;
            uint16_t ee_addr = (ft817.req[0] << 8) | ft817.req[1];
            if (CatDriver_Ft817_EEPROM_Read(ee_addr,&resp[0]) && ee_addr < 0x1925)
            {
                // please note: in case of second addr being invalid
                // we still return success and two bytes, second data byte is 0 in this case
                CatDriver_Ft817_EEPROM_Read(ee_addr+1,&resp[1]);
                bc = 2;
            }
            // we now check if we are supposed to return config values
            else if (ee_addr > 0x7FFF)
            {
#if defined(PMR171_BOARD) && defined(PMR171_CAT)
                UiConfiguration_ReadInUse(ee_addr & 0x7FFF, (uint16_t*)&resp[0]);   /* later-store: never a value kept for a later version */
#else
                ConfigStorage_ReadVariable(ee_addr & 0x7FFF, (uint16_t*)&resp[0]);
#endif
                bc = 2;
            }
            else
            {
                bc = 1;
            }
            break;
        }
        case FT817_EEPROM_WRITE:
        {
            // no op in most cases
            resp[0] = 0;
            bc = 1;
            uint16_t ee_addr = (ft817.req[0] << 8) | ft817.req[1];
            if (ee_addr < 0x1925)
            {
                CatDriver_Ft817_EEPROM_Write(ee_addr,&ft817.req[2]);
                CatDriver_Ft817_EEPROM_Write(ee_addr+1,&ft817.req[3]);
            }
            else if (ee_addr > 0x7FFF)
            {
                uint16_t ee_value16 = (ft817.req[3] << 8) | ft817.req[2];
#if defined(PMR171_BOARD) && defined(PMR171_CAT)
                /* ft817-ee-guard: a settings row's own set, never the raw store; NACK when refused */
                if (Pmr171Cat_EeWrite(ee_addr & 0x7FFF, ee_value16, cat_driver.cat_ptt_active) != 0)
                {
                    resp[0] = 0xFF;
                }
#elif defined(PMR171_BOARD)
                (void)ee_value16;   /* ft817-ee-guard: no settings table in this image: NACK */
                resp[0] = 0xFF;
#else
                ConfigStorage_WriteVariable(ee_addr & 0x7FFF, ee_value16);
#endif
            }

            break;
        }
        case FT817_READ_TX_STATE:
            if(RadioManagement_IsTxDisabled()||(ts.txrx_mode != TRX_MODE_TX))
            {
                resp[0] = 0;
                bc = 1;
            }
            else
            {
                // PWR / SWR
                resp[0] =(limit_4bits(roundf(swrm.fwd_pwr))<<4)+limit_4bits(roundf(swrm.vswr_dampened));
                // ALC / MOD
                resp[1] = (limit_4bits(0)<<4)+limit_4bits(0);
                bc = 2;
            }

            break;
        case FT817_READ_RX_STATE: /* E7 */
            resp[0] = (uint8_t)roundf(sm.s_count*0.5);   //S-Meter signal
            bc = 1;
            break;
        case FT817_PTT_STATE:
        {
            uint8_t tx_state = limit_4bits(roundf(swrm.fwd_pwr));
            tx_state |= is_splitmode() ? 0x20 : 0x00;
            tx_state |= swrm.vswr_dampened > 3.0 ? 0x40 : 0x00;

            // the only correct response when in rx mode is 0xff, confirmed
            // with a real FT-817
            resp[0]= ts.txrx_mode == TRX_MODE_TX ? tx_state : 0xff;
            if(RadioManagement_IsTxDisabled())
            {
                resp[0] = 0xFF;
            }
            bc = 1;
            break;
        }
        case FT817_NOOP: /* FF sent out by HRD */
            break;
            // default:
            // while (1);

        case UHSDR_ID: /* used to identify the UHSDR EXTEND CAT SUPPORT */
            resp[0] = 'U';
            resp[1] = 'H';
            resp[2] = 'S';
            resp[3] = 'D';
            resp[4] = 'R';
            bc = 5;
            break;
            // default:
            // while (1);

        }
        CatDriver_InterfaceBufferPutData(resp,bc);
        /* Return data back */
    }
}

void CatDriver_HandleProtocol()
{

    if (CatDriver_GetInterfaceState() == CAT_DISCONNECTED)
    {
        if (ft817.state != CAT_INIT)
        {
            cat_buffer_reset();
            ft817.state = CAT_INIT;
        }
    }
    else
    {
        switch(ft817.state)
        {
        case CAT_INIT:
            ft817.state = CAT_CAT;
            /* fall through */  // this is for the compiler, the following comment is for Eclipse
            /* no break */
        case CAT_CAT:
            CatDriver_HandleCommands();
            break;
        }
    }

#if 1
    // TODO: factor out
    // handle emulated serial PTT Pin Handling
    if (CatDriver_PTTKeyChangedState())
    {
        if (CatDriver_PTTKeyPressed())
        {
            if (CatDriver_CatPttActive() == false)
            {
                CatDriver_CatEnableTX(true);
            }
        }
        else
        {
            if (CatDriver_CatPttActive() == true)
            {
                CatDriver_CatEnableTX(false);
                if (cdcvcp_ctrllines.dtr) // a closed port takes RTS with it: no release
                {
                    CAT_PTT_RELEASED(); // RTS let go; with the cable pulled cat_link_gone ends TX at once
                }
            }
            else
            {
                Pmr171PttStop_ProgramOff(); // tune-cat-stop: RTS dropped with no key-up of its own: it still ends a tune, the sweep and TUNE
            }
        }
    }
#endif
}
