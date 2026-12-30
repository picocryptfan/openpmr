/*  panelsim main scene: the stubs.  Each function here stands in for fork code
 *  that drives hardware, audio or DSP, or the menu, the RTC and the config store,
 *  and returns zero, false or NULL, or does nothing; each data object is zeroed.
 *  The ones that return something else are at the end, under "set by hand".
 *  Made from the fork's own prototypes, so the compiler checks each signature.
 *
 *  Licence: GNU GPLv3
 */
#include "keyer.h"
#include "pmr171_keyer_glue.h"
#include <string.h>
/* what each pointer stub returns: 4 KB of zeros (an empty string, a zeroed struct) */
static const unsigned char sim_zero[4096] __attribute__((aligned(8)));
#include "adc.h"
#include "audio_agc.h"
#include "audio_driver.h"
#include "audio_filter.h"
#include "audio_management.h"
#include "audio_nr.h"
#include "cat_driver.h"
#include "codec.h"
#include "pmr171_afx.h"
#include "pmr171_lights_glue.h"
#include "pmr171_keys_glue.h"
#include "config_storage.h"
#include "cw_decoder.h"
#include "cw_gen.h"
#include "osc_interface.h"
#include "osc_si5351a.h"
#include "pmr171_osc_glue.h"
#include "profiling.h"
#include "psk.h"
#include "rtc.h"
#include "rtty.h"
#include "serial_eeprom.h"
#include "soft_tcxo.h"
#include "uhsdr_board.h"
#include "uhsdr_digi_buffer.h"
#include "uhsdr_keypad.h"
#include "uhsdr_math.h"
#include "uhsdr_rtc.h"
#include "ui_driver.h"
#include "radio_management.h"
#include "ui_menu.h"
#include "ui_rotary.h"
#include "ui_vkeybrd.h"
#include "usb_host.h"
#include "usbh_hid.h"
#include "usbh_hid_keybd.h"

AudioDriverState ads;
agc_wdsp_params_t agc_wdsp_conf;
cw_config_t cw_decoder_config;
EventProfile_t eventProfile;
ADC_HandleTypeDef hadc1;
ADC_HandleTypeDef hadc2;
ADC_HandleTypeDef hadc3;
RTC_HandleTypeDef hrtc;
freq_adjust_point_t iq_adjust[64];
LoTcxo lo;
NoiseReduction2 NR2;
audio_nr_params_t nr_params;
psk_ctrl_t psk_ctrl_config;
const psk_speed_item_t psk_speeds[PSK_SPEED_NUM];
rtty_ctrl_t rtty_ctrl_config;
const rtty_shift_item_t rtty_shifts[RTTY_SHIFT_NUM];
const rtty_speed_item_t rtty_speeds[RTTY_SPEED_NUM];
SnapCarrier sc;
const SerialEEPROM_EEPROMTypeDescriptor SerialEEPROM_eepromTypeDescs[SERIAL_EEPROM_DESC_NUM];
SMeter sm;
__IO TransceiverState ts;

int sim_n_agc;   /* counted for the "set" scene */
/* the Receive rows' values (settings-move-3): read by the DSP, which the sim does not run */
#include "pmr171_lmsnr.h"
#include "pmr171_nb.h"
#include "pmr171_notch.h"
lLMS leakyLMS;
uint8_t pmr171_nr_type;
uint16_t pmr171_nb_tc_ms, pmr171_notch_bw_hz;
void AudioDriver_AgcWdsp_Set(void) { sim_n_agc++; }
int sim_n_edges, sim_n_edges_cw;   /* the Custom path's edges designed again, counted for "set", and those for CW */
void Pmr171Afx_SetEdges(bool cw) { sim_n_edges++; if (cw) sim_n_edges_cw++; }
uint16_t Pmr171Afx_PathOffset(uint16_t offset) { return offset; }   /* cw-live */
uint16_t pmr171_rx_edge[PMR171_EDGES] = { PMR171_RX_EDGE_LO_DEF, PMR171_RX_EDGE_HI_DEF, PMR171_CW_EDGE_LO_DEF, PMR171_CW_EDGE_HI_DEF };
uint8_t pmr171_band_pull;   /* pmr171_afx.c and pmr171_vox_glue.c are not built here */
volatile int32_t sim_translate_hz;   /* 0, but the startup scene: its checks all pass */
int32_t AudioDriver_GetTranslateFreq(void) { return sim_translate_hz; }
void AudioManagement_CalcIqPhaseGainAdjust(float32_t freq) { }
/* counted: the "set" scene checks each Settings row's setter keeps UHSDR's side effect (sim_main.c) */
int sim_n_txcomp, sim_n_beep, sim_n_beep_prep, sim_n_lineout, sim_n_chain;
void AudioManagement_CalcTxCompLevel(void) { sim_n_txcomp++; }
void AudioManagement_KeyBeep(void) { sim_n_beep++; }
void    AudioManagement_KeyBeepPrepare(void) { sim_n_beep_prep++; }
void 	 Codec_VolumeLineOut(uint8_t txrx_mode) { sim_n_lineout++; }
/* the Settings app's Display and Sound rows (settings-move): the values alone */
uint8_t pmr171_key_led, pmr171_led_level, pmr171_bt_vol, pmr171_bt_mic, pmr171_bt_music_vol;
int16_t pmr171_eq_rx[PMR171_EQ_PEAKS];
int16_t pmr171_eq_tx[PMR171_EQ_PEAKS];   /* the Transmit rows (settings-move-2): the values alone */
uint8_t pmr171_tx_comp, pmr171_vox_en, pmr171_vox_threshold;
int Pmr171Vox_Locked(void) { return 0; }
void AudioManagement_SetSidetoneForDemodMode(uint8_t dmod_mode, bool tune_mode) { }
void AudioNr_HandleNoiseReduction(void) { }
void AudioNr_Prepare(void) { }
const char* Board_BootloaderVersion(void) { return (const char*)sim_zero; }
void Board_EnableTXSignalPath(bool tx_enable) { }
void Board_GreenLed(ledstate_t state) { }
void Board_HandlePowerDown(void) { }
void Board_PostInit(void) { }
void Board_Powerdown(void) { }
bool Board_PttDahLinePressed(void) { bool r; memset(&r, 0, sizeof r); return r; }
bool Board_DitLinePressed(void) { bool r; memset(&r, 0, sizeof r); return r; }   /* tune-arms-auto: the tuner glue */
void Board_Reboot(void) { }
int sim_n_redled;   /* counted for the "set" scene's CW decoder row */
void Board_RedLed(ledstate_t state) { (void)state; sim_n_redled++; }
void Board_SelectLpfBpf(uint8_t group) { }
void Board_SetPaBiasValue(uint16_t bias) { }
bool CatDriver_CatPttActive(void) { bool r; memset(&r, 0, sizeof r); return r; }
void CatDriver_HandleProtocol(void) { }
void Codec_IQInGainAdj(uint8_t gain) { }
void Codec_MuteDAC(bool state) { }
void Codec_PrepareTx(uint8_t current_txrx_mode) { }
bool Codec_ReadyForIrqCall(void) { bool r; memset(&r, 0, sizeof r); return r; }
void Codec_RestartI2S(void) { }
void Codec_RestartI2S_Retry(void) { }
int sim_n_micmode, sim_n_encdisp;   /* counted for the "set" scene; the glue's encoder refresh, a no-op on the radio */
void Codec_SwitchMicTxRxMode(uint8_t mode) { sim_n_micmode++; }
void sim_encdisp(void) { sim_n_encdisp++; }
void Codec_SwitchTxRxMode(uint8_t txrx_mode) { }
void Codec_TxSidetoneSetgain(uint8_t mode) { }
void Codec_VolumeSpkr(uint8_t vol) { }
void ConfigStorage_CopySerial2Array(uint32_t Addr, uint8_t *buffer, uint16_t length) { }
void ConfigStorage_CopySerial2RAMCache(void) { }
uint16_t ConfigStorage_WriteVariable(uint16_t addr, uint16_t value) { uint16_t r; memset(&r, 0, sizeof r); return r; }
void CwDecoder_WpmDisplayClearOrPrepare(bool prepare) { }
void CwDecoder_WpmDisplayUpdate(bool force_update) { }
int sim_n_cwspeed, sim_n_dds, sim_n_cwdec;   /* counted for the "set" scene's CW rows */
void CwGen_SetSpeed(void) { sim_n_cwspeed++; }
void CwGen_DropKept(void) { }
bool CwGen_KeysKept(void) { return false; }
bool CwGen_KeptMoved(void) { return false; }
void CwGen_TxEnds(void) { }
void CwGen_TxOff(void) { }
/* fix-368-4: the end of an RTTY or PSK over: nothing is keyed in a scene */
void CwGen_Over(cwgen_over_t at) { (void)at; }
bool CwGen_TypedBusy(void) { return false; }
bool CwGen_TypedNext(bool asked) { (void)asked; return false; }
void CwGen_PaddleTap(bool dah_line) { (void)dah_line; }
bool Rtty_Modulator_Sending(void) { return false; }
void Rtty_Modulator_StartTX(void) {}
void CwGen_AbortSending(void) { }   /* the keyed move's unkey (#308): nothing is sending in a scene */
void softdds_configRunIQ(float32_t freq[2], uint32_t samp_rate, uint8_t smooth) { (void)freq; (void)samp_rate; (void)smooth; sim_n_dds++; }
void CwDecode_Filter_Set(void) { sim_n_cwdec++; }
/* settings-move-6: the glue's calls counted for the "set" scene (mainbuild.py renames them in the glue alone), then made */
int sim_n_lo, sim_n_demoddisp, sim_n_fmdev, sim_n_subgen, sim_n_subdet, sim_n_burst;
void UiDriver_FrequencyUpdateLOandDisplay(bool full_update);
void UiDriver_UpdateDemodSpecificDisplayAfterParamChange(void);
void RadioManagement_FmDevSet5khz(bool is5khz);
void sim_lo(bool full_update) { sim_n_lo++; UiDriver_FrequencyUpdateLOandDisplay(full_update); }
void sim_demoddisp(void) { sim_n_demoddisp++; UiDriver_UpdateDemodSpecificDisplayAfterParamChange(); }
void sim_fmdev(bool is5khz) { sim_n_fmdev++; RadioManagement_FmDevSet5khz(is5khz); }
float sim_subgen_hz, sim_subdet_hz;   /* settings-move-7: the tone each was given, so a wrong index fails */
void AudioManagement_CalcSubaudibleGenFreq(float32_t freq) { sim_subgen_hz = freq; sim_n_subgen++; }
void AudioManagement_CalcSubaudibleDetFreq(float32_t freq) { sim_subdet_hz = freq; ads.fm_conf.subaudible_tone_det_freq = freq; sim_n_subdet++; }   /* the frequency kept, as audio_management.c */
void AudioManagement_LoadToneBurstMode(void) { sim_n_burst++; }
void DigiModes_Restore_BufferConsumer(void) { }
digi_buff_consumer_t DigiModes_Set_BufferConsumer(digi_buff_consumer_t consumer) { digi_buff_consumer_t r; memset(&r, 0, sizeof r); return r; }
int32_t DigiModes_TxBufferPutChar(uint8_t c, digi_buff_consumer_t source) { int32_t r; memset(&r, 0, sizeof r); return r; }
bool DigiModes_TxBufferRemove(uint8_t* c_ptr, digi_buff_consumer_t consumer) { bool r; memset(&r, 0, sizeof r); return r; }
void DigiModes_TxBufferReset(void) { }
void _Error_Handler(char *, int) { }
const char* Keypad_GetLabelOfButton(uint32_t id_button) { return (const char*)sim_zero; }
bool Keypad_IsAnyKeyPressed(void) { bool r; memset(&r, 0, sizeof r); return r; }
bool Keypad_IsKeyPressed(uint32_t key_num) { bool r; memset(&r, 0, sizeof r); return r; }
uint32_t Keypad_KeyStates(void) { uint32_t r; memset(&r, 0, sizeof r); return r; }
void Keypad_Scan(void) { }
void MX_USB_HOST_Process(void) { }
void Psk_Modem_Init(uint32_t output_sample_rate) { }
psk_modulator_t Psk_Modulator_GetState(void) { psk_modulator_t r; memset(&r, 0, sizeof r); return r; }
void Psk_Modulator_PrepareTx(void) { }
psk_modulator_t Psk_Modulator_SetState(psk_modulator_t newState) { psk_modulator_t r; memset(&r, 0, sizeof r); return r; }
RTC_TimeTypeDef sim_rtc; int sim_n_rtcset;   /* settings-time: the RTC the Time rows set; read back only once set, so other scenes stay as they were */
void Rtc_GetTime(RTC_HandleTypeDef *hrtc, RTC_TimeTypeDef *sTime, uint32_t Format) { if (sim_n_rtcset) *sTime = sim_rtc; }
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *hrtc, RTC_TimeTypeDef *sTime, uint32_t Format) { sim_rtc = *sTime; sim_n_rtcset++; return HAL_OK; }
void Rtty_Modem_Init(uint32_t output_sample_rate) { }
bool Si5351a_IsPresent(void) { bool r; memset(&r, 0, sizeof r); return r; }
bool Pmr171Osc_IsPresent(void) { return false; }   /* osc-own: pmr171_osc_glue.c, not built here */
void Pmr171Osc_Init(void) { }
void Pmr171Osc_RxAgain(void) { }
void Pmr171Expander_FrontRetry(uint32_t ms) { (void)ms; }
volatile uint8_t pmr171_cat_asleep;
void Pmr171Expander_SpeakerSleep(int asleep) { (void)asleep; }
bool SoftTcxo_HandleLoTemperatureDrift(void) { bool r; memset(&r, 0, sizeof r); return r; }
int UiDriverEncoderRead(const uint32_t encId) { int r; memset(&r, 0, sizeof r); return r; }
const char* UiMenu_GetSystemInfo(uint32_t* m_clr_ptr, int info_item) { return (const char*)sim_zero; }
int sim_menu_moves;   /* prompt-any: keys UHSDR's menu was given */
void UiMenu_RenderChangeItem(int16_t pot_diff) { sim_menu_moves++; }
void UiMenu_RenderChangeItemValue(int16_t pot_diff) { sim_menu_moves++; }
void UiMenu_RenderFirstScreen(void) { }
void UiMenu_RenderLastScreen(void) { }
void UiMenu_RenderMenu(MenuProcessingMode_t mode) { }
bool UiMenu_RenderNextScreen(void) { bool r; memset(&r, 0, sizeof r); return r; }
bool UiMenu_RenderPrevScreen(void) { bool r; memset(&r, 0, sizeof r); return r; }
/* UiVk_*: inline in ui_vkeybrd.h on the PMR-171 build (flash-trim-2) */
/* the CW beacon's and Koch's settings rows (pmr171_cwtext_glue.c, pmr171_koch_glue.c are not built here) */
uint8_t pmr171_cw_beacon_mode, pmr171_cw_beacon_dot = 3;
uint8_t pmr171_koch_lesson = 1, pmr171_koch_wpm = 20, pmr171_koch_eff;
/* the Olivia settings rows (pmr171_olivia_glue.c is not built here) */
uint8_t pmr171_olivia_pair = 6;
uint8_t pmr171_ft8_wd = 6, pmr171_decoder, pmr171_wefax_lpm = 2, pmr171_wefax_ioc;   /* settings-move-7: the table's rows, their defaults */
uint16_t pmr171_olivia_centre = 1500;
void Pmr171Olivia_Name(uint8_t pair, char *out, uint32_t cap) { (void)pair; if (cap) { strncpy(out, "OLIVIA 32/1000", cap - 1u); out[cap - 1u] = 0; } }
volatile pmr171_linkdiag_t pmr171_linkdiag;
void Pmr171LinkDiag_Max(volatile uint32_t *max, uint32_t t0) { (void)max; (void)t0; }   /* ft8-stall-4: the glue's timers, not timed here */
void Pmr171LinkDiag_Span(volatile uint32_t *max, volatile uint32_t *calls, uint32_t t0) { (void)max; (void)t0; *calls += 1u; }   /* linked-off: the uiapps glue times its staged draws here (pmr171_keys_glue.c is not in panelsim) */
volatile pmr171_knobdiag_t pmr171_knobdiag;   /* enc-step: the uikeys glue counts knob presses here */
uint32_t Pmr171Keys_Physical(void) { return 0u; }
int Pmr171Keys_TuneHeld(void) { return 0; }   /* tune-outside: TUNE is never held in the simulator */
_Bool Pmr171Keys_AnyDown(void) { return 0; }       /* no panel key held: start-up warnings run their full time */
uint32_t Pmr171Keys_Scan(uint32_t *raw) { if (raw) { *raw = 0u; } return 0u; }
int32_t Pmr171Keys_DialSteps(void) { return 0; }   /* dial-own: no knob turned */
void Pmr171Keys_DialDone(int lo_written) { (void)lo_written; }
uint8_t Pmr171Olivia_Refused(void) { return 0; }
uint8_t USBH_HID_GetASCIICode(HID_KEYBD_Info_TypeDef *info, uint32_t idx) { uint8_t r; memset(&r, 0, sizeof r); return r; }
HID_TypeTypeDef USBH_HID_GetDeviceType(USBH_HandleTypeDef *phost) { HID_TypeTypeDef r; memset(&r, 0, sizeof r); return r; }
HID_KEYBD_Info_TypeDef * USBH_HID_GetKeybdInfo(USBH_HandleTypeDef *phost) { return (HID_KEYBD_Info_TypeDef *)sim_zero; }

/* ---- set by hand ---- */
#include "usbh_core.h"
#include "sim_main.h"
USBH_HandleTypeDef hUsbHostHS;
float sim_adc_volts = 13.8f;

/* ADC1 is the supply voltage (UiDriver_HandleVoltage's scale: 10 mV steps,
 * voltmeter_calibrate + 900 over 2500); ADC2 and ADC3, the SWR bridge, read 0 */
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef* hadc)
{
    if (hadc != &hadc1) { return 0; }
    return (uint32_t)(sim_adc_volts * 100.0f * 2500.0f / (float)(ts.voltmeter_calibrate + 900));
}

/* on this board the meters glue reads the ADC inputs itself, through firmware/meters:
 * here the supply is the scene's volts (pwmt.voltage in 10 mV steps) and the SWR
 * bridge reads nothing */
#include "pmr171_meters_glue.h"
int Pmr171Meters_LowVoltLeft(uint32_t ms, int busy, uint32_t touched_ms) { (void)ms; (void)busy; (void)touched_ms; return -1; }
int Pmr171Meters_Tick(uint32_t ms)
{
    (void)ms;
    const uint32_t v = (uint32_t)(sim_adc_volts * 100.0f + 0.5f);
    const int changed = pwmt.voltage != v;
    pwmt.voltage = v;
    return changed;
}
int Pmr171Meters_UpdatePowerAndVSWR(void) { return 0; }
int Pmr171Meters_SwrLive(void) { return 1; }   /* tx-readout: ui_driver.c reads it in transmit */
float Pmr171Meters_SwrGateW(void) { return 0.0f; }   /* meter-fit-4: the SWR display's gate in the stock's watts (no carrier here) */
const char *Pmr171Meters_StartupTempRow(void) { return "ok"; }   /* a working NTC */
/* tune-wire: no raw-count curve here, so a tune keys as on a board not measured; but in the tsg scenes (sim_main.c) */
int sim_tsg;
extern void sim_tsg_raw(void *r);
extern uint32_t sim_tsg_drive(void);
int Pmr171Meters_RawKnown(void) { return sim_tsg; }
int Pmr171Meters_RawRest(float *fwd, float *rev) { *fwd = *rev = sim_tsg ? 62.0f : -1.0f; return sim_tsg; }
void Pmr171Meters_RawNow(float fwd_rest, float rev_rest, void *r) { (void)fwd_rest; (void)rev_rest; if (sim_tsg) sim_tsg_raw(r); }
float Pmr171Meters_RxVolts(void) { return sim_tsg ? 12.6f : 0.0f; }
uint32_t Pmr171Meters_Supply10mv(void) { return 0u; }     /* the stages: not read while keyed */
void Pmr171Meters_PwrRestart(void) { }   /* meter-reads: the sweep pass restarts the power average; no meter here */
#include "pmr171_txprotect_glue.h"
#include "pmr171_txrefuse_glue.h"
extern const char *sim_refused;
uint8_t sim_txr;
void Pmr171TxRefuse_Note(uint8_t reason) { sim_txr = reason; if (reason == TXR_SPUR) sim_refused = txr_text(TXR_SPUR); }   /* tx-indicator: only spur-guard's (alspur) is told in a scene */
const char *sim_refused, *sim_tripped;   /* chan-draw-2: a refusal's and a trip's text, each given once */
const char *Pmr171TxRefuse_Tick(void) { const char *t = sim_refused; sim_refused = NULL; return t; }
int Pmr171TxRefuse_Keyed(void) { return ts.txrx_mode == TRX_MODE_TX || ts.ptt_req || ts.tune; }   /* ft8-stall-3: a scene keys by setting these */
/* the TX protection: the sim never keys, and shows no status text */
uint8_t pmr171_tot_timer = PMR171_TOT_DEFAULT;
int Pmr171TxProtect_KeyUp(void) { return 0; }
/* the TX switching (tx-path): no scene keys up, so no step runs */
int Pmr171TxSwitch_VuRefused(uint32_t hz) { (void)hz; return 0; }   /* tx-vu: VHF/UHF taken as confirmed */
int Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod) { (void)hz; (void)dmod; return 0; }   /* fix-333-2 */
int Pmr171TxSwitch_VuSweepRefused(uint32_t lo, uint32_t hi) { (void)lo; (void)hi; return 0; }   /* vu-70-mend */
int Pmr171TxSwitch_VuModeSpanRefused(uint32_t lo, uint32_t hi, uint8_t dmod) { (void)lo; (void)hi; (void)dmod; return 0; }   /* fix-333-11 */
int Pmr171TxSwitch_KeyUpRefused(uint32_t hz) { (void)hz; return 0; }
int Pmr171TxSwitch_VuPath(uint32_t hz) { (void)hz; return 0; }   /* relay-rest-hf: taken as HF */
unsigned Pmr171TxSwitch_KeyOps(void *ops, int by) { (void)ops; (void)by; return 0; }
unsigned Pmr171TxSwitch_DriveOps(void *ops) { (void)ops; return 0; }
int Pmr171TxSwitch_Keyed(void) { return 0; }   /* usb-keyed: ui_driver.c asks it before the USB host's step */
void Pmr171TxSwitch_Ran(void) {}   /* stall guard: txswitch_glue.h's inline Run calls it; the tuner glue includes that header */
unsigned Pmr171TxSwitch_UnkeyOps(void *ops) { (void)ops; return 0; }
int Pmr171TxSwitch_Other(const void *o) { (void)o; return 0; }   /* 0: done (tx-fix-2) */
int Pmr171TxCarrier_Key(uint32_t hz) { (void)hz; return 0; }     /* 0: done (tx-carrier) */
void Pmr171TxCarrier_Unkey(int part) { (void)part; }
void Pmr171TxCarrier_RxCode(uint32_t hz) { (void)hz; }
int Pmr171TxCarrier_Faulted(void) { return 0; }                  /* tx-carrier-2: no unkey fault */
int32_t Pmr171TxCarrier_CwOffset(uint32_t hz) { (void)hz; return 0; }   /* bandpath-fix part 3: no CW carrier offset */
int32_t Pmr171TxCarrier_CwRxOffset(void) { return 0; }      /* fix-130-1: the receiver's CW offset; the sim draws the dial */
int32_t Pmr171TxCarrier_CwShownOffset(void) { return 0; }   /* fix-130-1: the screen shows the dial */
int Pmr171TxCarrier_IfRefused(uint32_t hz) { (void)hz; return 0; }   /* txif-import: the TX IF taken as loaded */
uint8_t pmr171_spur_tx;   /* spur-guard: off, as the radio's default */
int Pmr171TxCarrier_SpurRefused(uint32_t hz) { return (!pmr171_spur_tx && txr_spur(hz)) || txr_spur_shut(hz); }
uint8_t Pmr171TxCarrier_VuNo(uint32_t hz) { (void)hz; return 0; }   /* vu-2m-numbers: 70 cm by the mic in narrow FM, the sim's */
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz) { (void)hz; return 0; }   /* vu-open: a digital send's pre-check; no step is open here */
int Pmr171TxCarrier_NarrowFmByChip(uint32_t hz) { return hz >= 30000000u; }   /* the mic, the sim's source; the PMR-171's edge (txsw_fm_hi_hz) */
int Pmr171TxCarrier_FmHiRefused(uint32_t hz) { (void)hz; return 0; }   /* tx-vu: FM from 28 MHz taken as known */
int Pmr171TxCarrier_FmIqRefused(uint32_t hz) { (void)hz; return 0; }   /* fix-318-4: no carrier here */
int Pmr171TxCarrier_PathMoved(uint32_t hz) { (void)hz; return 0; }   /* fix-318-3 */
static int tune_keyup;
void Pmr171TxCarrier_TuneKeyUp(int on) { tune_keyup = on; }   /* tune-fm28: the tune flag around RadioManagement_Tune's key-up */
int Pmr171TxCarrier_TuneKeyUpOn(void) { return tune_keyup; }   /* pwr-watts: kept as the radio's (review-345-adds) */
uint16_t Pmr171EepromCal_SweepDw(uint32_t hz, uint8_t step) { (void)hz; (void)step; return 0u; }   /* sweep-fix: the bands with no tune step stay at step 1 here */
uint16_t Pmr171EepromCal_StepDw(uint32_t hz, uint8_t step) { (void)hz; (void)step; return 0u; }   /* tune-outside: no table, so the outside carrier is refused */
uint16_t Pmr171EepromCal_OutGives(uint32_t hz, uint16_t dw, uint8_t *held) { (void)hz; (void)dw; *held = 0; return 0u; }   /* tune-watts: and none in watts */
int Pmr171EepromCal_OutStart(uint32_t hz, uint16_t dw) { (void)hz; (void)dw; return 0; }
void Pmr171EepromCal_OutEnd(void) { }
int Pmr171EepromCal_CouplingHeld(uint32_t hz) { (void)hz; return 1; }   /* tx-vu-2: the store's coupling factors taken as held */
int Pmr171TxCarrier_Move(uint32_t hz) { (void)hz; return 0; }
void Pmr171TxCarrier_Reading(float fwd_w, float fit_w) { (void)fwd_w; (void)fit_w; }        /* txc-fm-digi-2: the FM power loop */
float Pmr171TxCarrier_VuW(uint32_t hz, uint8_t step, int *raised) { (void)hz; (void)step; *raised = 0; return 0.0f; }   /* vu-join: 2 m and 70 cm aren't keyed: the step alone */
int Pmr171TxCarrier_CwSignal(void) { return 1; }                  /* cw-meter: the steady counts take every result */
int Pmr171TxCarrier_MoveRefused(uint32_t hz) { (void)hz; return 0; }
void Pmr171TxCarrier_Abort(void (*rx_tune)(void)) { rx_tune(); }
void Pmr171TxSwitch_PinsInit(void) {}
void Pmr171TxSwitch_PinsLow(void) {}
int Pmr171TxSwitch_MoveRefused(uint32_t hz) { (void)hz; return 0; }
unsigned char pmr171_txsw_pins_up;
volatile unsigned short pmr171_txsw_unkey_fails;
unsigned char pmr171_watt_w = 21;
unsigned char pmr171_pa_temp_limit = 70;   /* pa-temp-limit */
unsigned char pmr171_pa_throttle = 50;     /* full-power */
signed char sim_held_c;                    /* full-power: the PA's degrees while heat holds the power, 0 not held (sim_main.c, PMR171_SIM_HELD) */
void Pmr171TxProtect_WattEarly(int early) { (void)early; }   /* vu-join */
void Pmr171TxProtect_SwrResult(float swr, float fwd_w, float fwd_x1_w, float shown_w) { (void)swr; (void)fwd_w; (void)fwd_x1_w; (void)shown_w; }
const char *sim_txprotect_txt;   /* store-v2-fix-4: a note scene's text, shown once through the notes' path */
const char *Pmr171TxProtect_Tick(uint32_t ms) { (void)ms; const char *t = sim_tripped; sim_tripped = NULL; if (t == NULL) { t = sim_txprotect_txt; sim_txprotect_txt = NULL; } return t; }
uint32_t Pmr171TxProtect_DriveMs(void) { return sim_tsg ? sim_tsg_drive() : 0u; }   /* tune-outside: no drive went on, but in the tsg scenes */
int Pmr171TxProtect_RestorePending(void) { return 0; }   /* chan-draw: the channel glue asks before a recall */
void Pmr171TxProtect_RestoreNow(void) { }   /* fix-374-2: none ever waits here */
int Pmr171TxProtect_LevelHeld(void) { return 0; }   /* band-drive-2: no hot PA in the simulator */
void Pmr171TxProtect_HoldStart(uint8_t asked) { (void)asked; }   /* band-drive-3 */
float Pmr171TxProtect_SwrLast(void) { return 1.0f; }   /* tx-readout: ui_driver.c reads it in transmit; the scenes hand TxInfo their own */
/* store-v2-fix-4: the channel store's closed state and Reset store (pmr171_chan_glue.c is not built here) */
int sim_store_closed, sim_store_resets, sim_restarts;   /* sim_store_closed: Reset store's offer, 1-5 (store-next-7) */
int Pmr171Chan_Closed(void) { return sim_store_closed == 1 || sim_store_closed >= 4; }   /* as the glue: 2 and 3 are open stores */
int Pmr171Chan_ResetOffer(void) { return sim_store_closed; }   /* store-asks 3 */
uint32_t Pmr171Flash_ImageEnd(void) { return 0x08130000u; }   /* layout-11: the image ends in sector 9 */
int Pmr171Chan_IsChs2(void) { return 1; }   /* store-v3-2: HELLO_ACK bit 30 */
int Pmr171Chan_NewStore(void) { return 1; }   /* store-next-7: its second word's bit 4 */
int Pmr171Chan_ResetStore(void) { if (!sim_store_closed) return 0; sim_store_resets++; return 1; }
void Pmr171Chan_Restart(void) { sim_restarts++; }
void Pmr171TxProtect_DriveOn(void) { }   /* txprotect-trips: the SWR watchdog's start */
int Pmr171Power_Poll(void) { return 0; }  /* no power key in the simulator */
extern uint32_t sim_ms;   /* scene.c: the ui scenes advance it */
int sim_audio_stopped;   /* sim_main.c: the txnoaudio scene */
/* the PTT release timer's clock (radio_management.c). No interrupt runs here, so a wait on one moves by its reads of the
 * clock: each sends one muted block, as the audio interrupt does, or with that stopped takes a ms, as SysTick does.
 * Any other wait (the key-up's, for the T/R parts) moves on too: 20,000 reads at one ms make that ms go by */
uint32_t HAL_GetTick(void)
{
    static uint32_t at, reads;
    if (at != sim_ms) { at = sim_ms; reads = 0; }
    else if (++reads >= 20000u) { reads = 0; sim_ms++; }
    if (ts.audio_dac_muting_buffer_count > 0)
    {
        if (sim_audio_stopped) sim_ms++;
        else ts.audio_dac_muting_buffer_count--;
    }
    return sim_ms;
}

/* of AudioDriver_SetProcessingChain only the lines the UI reads back: the filter path
 * picked for the mode, and its descriptor */
void AudioDriver_SetProcessingChain(uint8_t dmod_mode, bool reset_dsp_nr)
{
    sim_n_chain++;
    ts.filter_path = AudioFilter_NextApplicableFilterPath(PATH_ALL_APPLICABLE | PATH_LAST_USED_IN_MODE,
                                                          AudioFilter_GetFilterModeFromDemodMode(dmod_mode), ts.filter_path);
    ts.filters_p = &FilterPathInfo[ts.filter_path];
}

/* an empty config store: every read fails, so each setting takes its default, as on a
 * radio whose store is blank.  (Returning 0 here left the caller's value uninitialised,
 * which turned on transverter mode x2 and so doubled the large frequency.) */
uint16_t ConfigStorage_ReadVariable(uint16_t addr, uint16_t *value) { return 1; }

/* ui_menu.c's colour map, which the scope trace, grid and labels read their colours
 * through (stubbed to nothing, the scope trace was drawn black) */
static const ColorNameValue sim_colours[SPEC_MAX_COLOUR] =
{
    { White, "Whit" }, { Grey, "Grey" }, { Blue, "Blue" }, { Red, "Red1" }, { Red2, "Red2" },
    { Red3, "Red3" }, { Magenta, "Mgnt" }, { Green, "Gren" }, { Cyan, "Cyan" }, { Yellow, "Yelw" },
    { Orange, "Oran" }, { Cream, "Crea" }, { Black, "Blck" }, { Grey1, "Gry1" }, { Grey2, "Gry2" },
    { Grey3, "Gry3" }, { Grey4, "Gry4" }, { Grey5, "Gry5" }, { Grey6, "Gry6" },
};
void UiMenu_MapColors(uint32_t color, char* options, volatile uint32_t* clr_ptr)
{
    const ColorNameValue* cnv = &sim_colours[color < SPEC_MAX_COLOUR ? color : SPEC_GREY];
    if (options != NULL) { strcpy(options, cnv->name); }
    *clr_ptr = cnv->value;
}

/* pmr171_rfpath_glue.c pulls in the expanders, so the TX check's filter
 * selection is a stub here: unknown, which the check refuses. fix-133-8: the relay
 * scenes that start a tune (rlykeys, rlyauto, rlywait) set sim_rfp_tables, and the
 * selection then answers from rfpath's own tables (rfp_variant_for, rfp_target) for
 * board row 0, as the glue does with that board; tunfail and the rest keep unknown. */
#include "pmr171_rfpath_glue.h"
#include "pmr171_power_glue.h" /* after the UHSDR headers */
#include "rfpath.h"
#include "rfp_board.h"

volatile pmr171_diag_t pmr171_diag; /* the fork's counters (rx-screen) land here */
int sim_rfp_tables;
/* rfpath.c's variant read (rfp_variant_a_read), not called here: no expanders in the sim */
expander_status_t expander_read_inputs(expander_t *ex, unsigned n, uint16_t *pins)
{
    (void)ex; (void)n; (void)pins;
    return EXP_IO;
}
int Pmr171RfPath_Selection(uint32_t hz, uint8_t *bpf_entry, uint8_t *lpf)
{
    rfp_variant_t v;
    rfp_target_t t;
    if (sim_rfp_tables && rfp_variant_for(rfp_board_rows[0].a, 0xFFu, rfp_board_rows[0].model, &v) == RFP_OK
        && rfp_target(hz, &v, 0, &t) == RFP_OK)
    {
        *bpf_entry = t.bpf_entry;
        *lpf = t.lpf;
        return 1;
    }
    *bpf_entry = 0;
    *lpf = 0;
    return 0;
}

/* The speaker volume (audio-ear): unity sample gain, and no amp to set. */
float Codec_VolumeSpkrStep(uint8_t step) { (void)step; return 1.0f; }
#include "pmr171_expander_glue.h"
void Pmr171Expander_SpeakerAmp(void) { }
rfp_board_inputs_t pmr171_board_in = { 0, 0, 0xFFu, 0xFFu };   /* owner-asks: no board read in the sim */
int sim_ma, sim_ma_applied;   /* owner-asks part 2: the model* scenes' mismatch, and the answer's applies */
void sim_ma_set(int on, unsigned model) { sim_ma = on; pmr171_board_in.saved_model = (uint8_t)model; }
void Pmr171Expander_ApplyAnswer(void) { sim_ma_applied++; }
_Bool Pmr171Expander_ModelAsk(void) { return sim_ma && pmr171_model_ask == 0; }

/* the text screen's copy of a decoder's character (pmr171_uimodes_glue.c is not in this build) */

#include <stdint.h>
volatile uint8_t pmr171_eepromcal_result = 0x02;   /* PMR171_EEPROMCAL_ALREADY: the start-up view's EEPROM row says ok */
int Pmr171EepromCal_Loaded(void) { return pmr171_eepromcal_result == 0x01 || pmr171_eepromcal_result == 0x02; }   /* as pmr171_eepromcal_glue.c */
#include "txswitch.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_eepromcal_glue.h"   /* watts-screen: the real prototypes, and wattset's words */
volatile uint8_t pmr171_txcal_status = 0u;   /* EEPROMCAL_OK: this boot's drive read passed (legacy-startup-fix) */
txsw_cal_t pmr171_txcal = { .ok = 1u };      /* so the start-up view's TX calibration row says ok */
int Pmr171EepromCal_HfFactor(uint32_t hz, uint8_t step, float *pf) { (void)hz; (void)step; (void)pf; return 0; }   /* hf-power: no board here, UHSDR's factor */
int Pmr171EepromCal_VuFactor(uint32_t hz, uint8_t step, float *pf) { (void)hz; (void)step; (void)pf; return 0; }   /* vu-pra: no board here, UHSDR's factor */
int Pmr171EepromCal_TxFactor(uint32_t hz, uint8_t step, uint8_t cap, float *pf) { (void)hz; (void)step; (void)cap; if (sim_tsg) *pf = 0.2f; return sim_tsg; }   /* pwr-watts: as the HF rule's above */
uint8_t Pmr171EepromCal_PwrUnmeasuredStep(void) { return 0; }   /* fix-66-4: no board here, the step as before */
float Pmr171EepromCal_MoveFactor(uint32_t hz, uint8_t step, uint8_t cap, float keyed) { (void)hz; (void)step; (void)cap; return keyed; }
int Pmr171TxProtect_Stepped(void) { return 0; }   /* review-66 */   /* tx-vu-4: as the HF rule's 0 above */
int sim_power_steps;   /* power-steps: 1 in the pwrstep scene, the PMR-171's steps; else UHSDR's levels */
int Pmr171EepromCal_PowerSteps(void) { return sim_tsg || (sim_power_steps); }
uint8_t Pmr171EepromCal_WindowStep(uint8_t step) { return step; }   /* window-guard: no calibration here, no window */
int Pmr171EepromCal_WindowOn(void) { return 0; }   /* ten-window: nor a row to cross into */
float Pmr171EepromCal_WindowRead(uint32_t hz, uint8_t step, uint8_t cap, uint32_t v10mv, float now) { (void)hz; (void)step; (void)cap; (void)v10mv; return now; }
uint16_t *Pmr171EepromCal_PwrPoint(uint8_t slot, uint8_t point) { (void)slot; (void)point; return 0; }   /* pwr-table: no store here; the rows show 0 */
void Pmr171EepromCal_PwrPointSaved(uint8_t slot, uint8_t point) { (void)slot; (void)point; }   /* fix-318-3: no store here */
uint8_t Pmr171EepromCal_StoreLevel(uint8_t level, uint16_t form) { (void)form; return level; }   /* count-freeze: nor watts set */
int Pmr171EepromCal_PwrPointRemeasure(uint8_t slot, uint8_t point) { (void)slot; (void)point; return 0; }
void Pmr171EepromCal_UserCalMove(void);
void Pmr171EepromCal_UserCalMove(void) { }   /* no factory values in the sim */
void Pmr171EepromCal_PwrTabMark(void) { }   /* fix-318-3: no power table in the sim */
int Pmr171EepromCal_LoadDefault(uint16_t id, int load_default, int marked) { (void)id; (void)marked; return load_default != 0; }   /* import-boot: no import here */
uint8_t Pmr171EepromCal_StepInEffect(uint8_t step, int fm) { (void)fm; return step; }
uint8_t Pmr171EepromCal_StepTop(int fm) { return fm ? 25u : 30u; }
uint8_t Pmr171EepromCal_StepStock(void) { return 25u; }
const char *Pmr171EepromCal_PwrWNote(uint32_t hz) { (void)hz; return NULL; }   /* fix-66-8: no board here, no note */
uint8_t Pmr171EepromCal_HeldBy(uint32_t hz, int8_t *deg_c) { (void)hz; *deg_c = sim_held_c; return sim_held_c ? 1u : 0u; }   /* full-power: a hot PA by HELD=degrees */
const char *Pmr171EepromCal_HeldWord(char *out, size_t n) { return sim_held_c ? (snprintf(out, n, "hot %dC", sim_held_c), out) : NULL; }
uint8_t Pmr171EepromCal_HeldStep(uint8_t step) { return sim_held_c && step > 20u ? 20u : step; }
const char *Pmr171EepromCal_PwrWHoldRefused(uint16_t dw, char *buf, size_t n) { (void)dw; (void)buf; (void)n; return NULL; }   /* pwr-hold-20: taken */
extern uint16_t pmr171_pwr_w;
const char *Pmr171EepromCal_SetPwrW(uint16_t dw, char *buf, size_t n) { (void)buf; (void)n; pmr171_pwr_w = dw; pmr171_low_power = 1u; return NULL; }   /* watts-power: taken */
void Pmr171EepromCal_StepForm(void) { pmr171_pwr_w = 0; pmr171_low_power = 1u; }   /* watts-power: a step set by hand; watts-screen: keyed as set */
void Pmr171EepromCal_PwrStoreRead(void) { }
/* watts-power-3: no drive here: the level alone, and no channel in watts */
const char *Pmr171EepromCal_RemotePwrW(uint16_t dw) { pmr171_pwr_w = dw; return NULL; }
int Pmr171EepromCal_PctOn(void) { return 0; }
uint8_t pmr171_vu_chan;     /* vu-watts: V/UHF isn't keyed here */
int Pmr171EepromCal_VuRaised(uint32_t hz) { (void)hz; return 0; }
uint16_t Pmr171EepromCal_VuOver(uint32_t hz, uint8_t *form) { (void)hz; *form = 1; return 0; }   /* vu-watts-2 */
uint16_t Pmr171EepromCal_PwrSetDw(uint32_t hz) { (void)hz; return pmr171_pwr_w; }
void Pmr171EepromCal_PutForm(uint8_t level, uint16_t store) { (void)store; RadioManagement_SetPowerLevel(ts.band, (power_level_t)level); }
void Pmr171EepromCal_PutChan(uint8_t watts, uint8_t step, uint16_t own) { (void)watts; (void)own; Pmr171EepromCal_PutForm((uint8_t)(PMR171_POWER_STEPS - step), 0); }
uint8_t Pmr171EepromCal_ChanWatts(uint8_t *under) { *under = 0; return 0; }
int Pmr171EepromCal_WattsHere(void) { return 0; }                     /* watts-app: CHAN's watts, not in the simulator */
uint8_t Pmr171EepromCal_ChanByte(uint16_t dw, uint8_t *level) { (void) dw; *level = 0; return 0; }
uint16_t Pmr171EepromCal_ChanDw(uint8_t byte) { (void) byte; return 0; }
int Pmr171EepromCal_FormLess(uint32_t hz, uint8_t level, uint16_t store) { (void)hz; (void)store; return level > ts.power_level; }
int Pmr171EepromCal_PwrWBuilt(uint32_t hz) { (void)hz; return 0; }
/* watts-screen: no board here, so power is in steps, till a scene sets sim_watts: then a figure set is shown as set and a
 * step as about a fifth of it in watts, made up for the picture, and the knob has the real stops. sim_most_dw: the most the
 * band gives; sim_no_watts: why it has none */
int sim_watts;
uint16_t sim_most_dw;
const char *sim_no_watts;
#include "wattstab.h"
#include "pmr171_uikeys_glue.h"
int Pmr171EepromCal_PwrWBad(uint32_t hz) { (void)hz; return 0; }
/* watts-screen: the tuner glue asks this: the SWR trip acts from 0.9 W, as on the measured radio */
uint16_t Pmr171Meters_TripFloorDw(uint32_t hz) { (void)hz; return 9u; }
uint16_t Pmr171EepromCal_KeyedDw(uint32_t hz, uint8_t *most) 
{
    (void)hz;
    *most = sim_watts && sim_most_dw != 0u && pmr171_pwr_w > sim_most_dw;
    return !sim_watts ? 0u : *most ? sim_most_dw : pmr171_pwr_w ? pmr171_pwr_w : (uint16_t)(RadioManagement_PowerStepSet() * 2u);
}
int Pmr171EepromCal_ByWatts(uint32_t hz) { (void)hz; return sim_watts && !pmr171_pwr_by; }
const char *Pmr171EepromCal_NoWatts(uint32_t hz) { (void)hz; return sim_no_watts; }
uint16_t Pmr171EepromCal_PwrNext(int dir) { uint8_t m; return wattset_stop(Pmr171EepromCal_KeyedDw(0, &m), dir); }
uint16_t Pmr171EepromCal_StepWatts(uint32_t hz, pwrtab_kind_t kind, uint8_t step) { (void)hz; (void)kind; return sim_watts ? (uint16_t)(step * 2u) : 0u; }
/* watts-about: the measured board's bands, on power range 1, which was read on all of them, in receive */
int Pmr171EepromCal_WattsRead(uint32_t hz) { return wattstab_measured(EEPROMCAL_MODEL_PMR171, 2u, 1u, hz); }
int Pmr171EepromCal_PwrRead(void) { return Pmr171EepromCal_WattsRead(RadioManagement_GetTXDialFrequency() + (uint32_t)Pmr171UiKeys_XitHz()); }
wattset_show_t Pmr171EepromCal_PwrShow(uint32_t hz, uint16_t *dw, uint16_t *asked)
{
    uint8_t m;
    *asked = 0;
    *dw = Pmr171EepromCal_KeyedDw(hz, &m);
    return *dw == 0u || (pmr171_pwr_w == 0u && pmr171_pwr_by) ? WATTSET_SHOW_STEP : !pmr171_pwr_w ? WATTSET_SHOW_ABOUT
         : wattset_show_at(m ? WATTSET_SHOW_MOST : WATTSET_SHOW_SET, Pmr171EepromCal_PwrRead());
}
const char *Pmr171EepromCal_PwrText(char *out, size_t n)
{
    uint16_t dw, asked;
    const wattset_show_t k = Pmr171EepromCal_PwrShow(0, &dw, &asked);
    return k == WATTSET_SHOW_STEP ? NULL : wattset_text(k, dw, asked, out, (unsigned)n);
}
uint8_t Pmr171EepromCal_ChanTurn(uint32_t hz, pwrtab_kind_t kind, int chip, uint8_t watts, uint8_t step, int delta, uint8_t *under)
{ (void)hz; (void)kind; (void)chip; (void)watts; (void)step; (void)delta; (void)under; return 0xFFu; }
const char *Pmr171EepromCal_ChanText(uint32_t hz, pwrtab_kind_t kind, int chip, uint8_t watts, uint8_t step, char *out, size_t n)
{ (void)hz; (void)kind; (void)chip; (void)watts; (void)step; (void)out; (void)n; return NULL; }
uint8_t Pmr171EepromCal_FreshW(uint16_t dw) { (void)dw; return 0; }
int Pmr171EepromCal_PwrWOn(uint32_t hz) { (void)hz; return 0; }   /* tuner-floor: power in steps here */
uint16_t Pmr171EepromCal_PwrWFloor(uint32_t hz, uint8_t floor) { (void)hz; (void)floor; return 0; }
uint16_t Pmr171EepromCal_PwrWTune(uint32_t hz, uint8_t step) { (void)hz; (void)step; return 0; }

/* The MODE key sets FT8, JS8 or WSPR (id 523) through the FT8 glue, which panelsim doesn't build: the
 * glue's own store, so a pick from the mode list turns the decoder off here as on the radio. */
extern uint8_t pmr171_ft8_mode;
void Pmr171Ft8_SetMode(uint8_t mode) { pmr171_ft8_mode = mode <= 8u ? mode : 0u; }

/* The channel and scan glue is built (chan-draw) through chan.c, which has its channels. */
#include "pmr171_chanui_glue.h"
volatile uint32_t pmr171_nb_pulses;    /* pmr171_nb.c, not built here: the DSP pop-up shows 0 pulses */
const char *Pmr171Sat_Tick(uint32_t ms) { (void)ms; return NULL; }   /* pmr171_sat_glue.c, not built here: no tracking on the panel */
uint8_t Pmr171Sat_Count(void) { return 0; }   /* SAT LIST: no sets on the panel */
void Pmr171Sat_RowText(uint8_t row, char *buf, uint8_t n) {
    static const char t[] = "No sets (the app)";
    uint8_t k = 0;
    (void)row;
    if (n == 0) return;
    for (; k + 1 < n && t[k]; k++) buf[k] = t[k];
    buf[k] = 0;
}
void Pmr171Sat_Pick(uint8_t row) { (void)row; }
/* pmr171_menu_glue.c: the mode panels' UHSDR rows (modes-set) */
int32_t Pmr171Menu_ModeGet(unsigned ctl) { (void)ctl; return 0; }
void Pmr171Menu_ModeSet(unsigned ctl, int32_t v) { (void)ctl; (void)v; }
void Pmr171Menu_ModeText(unsigned ctl, char *buf, unsigned n) { (void)ctl; if (n > 1) { buf[0] = '-'; buf[1] = 0; } else if (n) buf[0] = 0; }

/* am-bench: pmr171_amlin_glue.c, not built here: AM's map is the TX audio's, and no screen shows it */
#include "pmr171_amlin_glue.h"
void Pmr171AmLin_Power(void) { }
/* settings-g7-10: the GPS and APRS glue are not built here; their settings as plain values */
uint8_t pmr171_gps_en = 1, pmr171_gps_grid = 1, pmr171_gps_out, pmr171_aprs_int, pmr171_aprs_ssid = 9, pmr171_aprs_path = 1, pmr171_aprs_sym, pmr171_kiss_tnc;
uint8_t pmr171_usb_control = 1;   /* usb-control: OPCTL_USB_DEFAULT, Allow */
/* settings-g7-10: the crypt and hop glue are not built here: their settings, and the hop's restart and the keys' reload counted */
uint8_t pmr171_crypt_on, pmr171_crypt_slot = 1, pmr171_crypt_rx, pmr171_crypt_own = 1, pmr171_crypt_target;
uint8_t pmr171_hop_on, pmr171_hop_set, pmr171_hop_rate = 10, pmr171_hop_pattern, pmr171_hop_time;
uint32_t pmr171_hop_start, pmr171_hop_end;
uint16_t pmr171_hop_step = 25, pmr171_hop_mem_first = 1, pmr171_hop_mem_last = 10, pmr171_hop_hold = 30;
int sim_n_hop, sim_n_keys, sim_hop_refuse;
void Pmr171Hop_Changed(void) { sim_n_hop++; if (sim_hop_refuse) pmr171_hop_on = 0; }
const char *Pmr171Hop_Note(void) { return sim_hop_refuse ? "No key in the slot" : NULL; }
void Pmr171Crypt_KeysChanged(void) { sim_n_keys++; }

/* the FT8 station (pmr171_ft8_glue.c on the radio): the table's text row */
#include <stdio.h>
#include <string.h>
static char sim_station[17];
void Pmr171Ft8_StationText(char *out, size_t cap) { snprintf(out, cap, "%s", sim_station); }
int Pmr171Ft8_SetStation(const uint8_t *t, uint16_t n) { if (n >= sizeof sim_station) return 3; memcpy(sim_station, t, n); sim_station[n] = 0; return 0; }

/* the tuner glue's relay driver: no expanders in the sim (none started, so no relay moves) */
#include "expander.h"
#include "pmr171_expander_glue.h"
#include "softi2c.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
int sim_bus_free, sim_i2c_fail;   /* relays-on-2: the relay scenes free the codec's bus and fail every bus write */
softi2c_status_t softi2c_write(const softi2c_bus_t *bus, uint8_t addr7,
                               const uint8_t *data, size_t len) { sim_relay_writes++; return sim_i2c_fail ? SOFTI2C_NACK : SOFTI2C_OK; }
char sim_rly_log[32];             /* relays-on-2: each group 0 code put on exp 6 bits 0-3, as a digit */
unsigned sim_rly_n;
static uint16_t sim_exp_out[16];  /* the expanders' outputs as written, read back by expander_output */
int Pmr171Codec_BusFree(void) { return sim_bus_free; }
unsigned sim_relay_writes;   /* exp 5 and 6 writes and bus writes: the T scenes count them (sim_main.c) */
expander_status_t expander_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value)
{
    if (n == EXP_ROW_STROBE || n == EXP_ROW_LATCH) sim_relay_writes++;
    if (n == EXP_ROW_LATCH && mask == 0xFu && sim_rly_n < sizeof sim_rly_log - 1u) sim_rly_log[sim_rly_n++] = (char)('0' + (value & 0xFu));
    if (n < 16u) sim_exp_out[n] = (uint16_t)((sim_exp_out[n] & ~mask) | (value & mask));
    return EXP_OK;
}
#ifdef PMR171_TUNER_RELAYS
/* update-113: the glue's relay pulse (expander_relay_pulse, fix-104-2) as the relay scenes see it: each pulse's
 * group and code as two digits, and whether its 10 ms strobe waits on the cycle counter (Pmr171Expander_WaitMs).
 * The pulse's own steps (exp 5 bit 10 for relays 4-19, no code put back) are test_expander's. */
unsigned sim_pulse_n, sim_pulse_cc;
char sim_pulse_log[64];
void Pmr171Expander_WaitMs(unsigned ms) { }
static const exp_relay_wiring_t sim_wiring = { EXP_PMR171, 0u, 3u, { { 0u, EXP_STROBE_LOW_NIBBLE, EXP_LATCH_SEL(0), 0u, 1u },
    { 4u, EXP_STROBE_HIGH_NIBBLE, EXP_LATCH_SEL(1), 1u, 0u }, { 8u, EXP_STROBE_HIGH_NIBBLE, EXP_LATCH_SEL(2), 0u, 0u } }, NULL, 0u, 0u, EXP_STROBE_LOW_NIBBLE };   /* expander.c's row (no start-up here) */
const exp_relay_wiring_t *expander_relay_wiring(uint8_t model, uint8_t variant) { (void)variant; return model == EXP_PMR171 ? &sim_wiring : NULL; }
expander_status_t expander_relay_pulse(expander_t *ex, const exp_relay_wiring_t *w, unsigned g, uint8_t code, void (*wait_ms)(unsigned ms))
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    if (!ex || !w || g >= w->n_groups || code > 15u) return EXP_BADARG;
    if ((ex->started & both) != both) return EXP_NOT_STARTED;
    if (2u * sim_pulse_n + 2u < sizeof sim_pulse_log)
    {
        sim_pulse_log[2u * sim_pulse_n] = (char)('0' + g);
        sim_pulse_log[2u * sim_pulse_n + 1u] = "0123456789ABCDEF"[code];
        sim_pulse_log[2u * sim_pulse_n + 2u] = 0;
    }
    sim_pulse_n++; sim_pulse_cc += wait_ms == Pmr171Expander_WaitMs; sim_relay_writes++;
    return sim_i2c_fail ? EXP_IO : EXP_OK;
}
expander_status_t expander_relay_rest(expander_t *ex) { return ex && ex->rest_due ? EXP_IO : EXP_OK; }   /* relay-rest */
expander_status_t expander_relay_restart(expander_t *ex)   /* relay-gate-2: the sim's rows answer unless sim_i2c_fail */
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    if (!ex) return EXP_BADARG;
    if (!sim_i2c_fail) ex->started |= both;
    return (ex->started & both) == both ? EXP_OK : EXP_IO;
}
expander_status_t expander_relay_check(expander_t *ex) { return ex && !sim_i2c_fail ? EXP_OK : EXP_IO; }   /* relay-follow */
int expander_relay_mismatch(const expander_t *ex) { (void)ex; return 0; }   /* relay-follow-2: the sim's rows read back */
int expander_relay_rows(const expander_t *ex)   /* relay-follow: expander.c's */
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    return ex && (ex->started & both) == both;
}
#endif
uint16_t expander_output(const expander_t *ex, unsigned n) { return n < 16u ? sim_exp_out[n] : 0u; }
int expander_relays_set(const expander_t *ex)   /* fix-26-7: expander.c's, the start-up sequence's flag as a scene sets it */
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    return ex && ex->relays_set && (ex->started & both) == both;
}
static void sim_i2c_delay(void *ctx) { }   /* relays-on-3: the latch's strobe wait calls the bus delay; the firmware's bus has one */
static const softi2c_bus_t sim_i2c = { .delay = sim_i2c_delay };
expander_t pmr171_expanders = { .bus = &sim_i2c };
const expander_init_t expander_startup[EXPANDER_COUNT] = {{0}};
#pragma GCC diagnostic pop
uint8_t Pmr171Dec_Covers(void) { return 0; }   /* SSTV holds the spectrum window: never in the panel */

/* The firmware update's glue (pmr171_fwupdate_glue.c) as it runs, with nothing in the way (no TX,
 * battery fine) and no restart: a key closes the question as the glue's cancel does. */
#include "pmr171_fwupdate_glue.h"
#include "pmr171_uiapps_glue.h"
#include "fwupdate.h"
static fu_t sim_fu;
static int sim_fu_went;   /* notices that went ahead (no restart here) */
int sim_fu_up(void) { return sim_fu.up; }
int sim_fu_gone(void) { return sim_fu_went; }
int Pmr171Update_Up(void) { return fu_local_only(&sim_fu); }   /* a link's keys refused while it is up */
int Pmr171Update_NoticeUp(void) { return sim_fu.up && sim_fu.notice; }
/* The serial update's BEGIN as the glue runs it with every check passing: the same question, its own lines. */
void sim_su_begin(void)
{
    const fu_env_t e = { 0 };
    uint8_t w = 0;
    if (fu_notice(&sim_fu, &e, HAL_GetTick(), &w) == FU_OK) { Pmr171UiApps_UpdateNoticeSerial(); }
}
/* Back to the stock firmware: always the question. */
void sim_su_stock(int goes)
{
    const fu_env_t e = { 0 };
    uint8_t w = 0;
    if (fu_request(&sim_fu, &e, HAL_GetTick(), &w) == FU_OK) { Pmr171UiApps_UpdateAskStock(goes); }
}
uint8_t Pmr171Update_Request(uint8_t *why)
{
    const fu_env_t e = { 0 };
    uint8_t w = 0;
    const uint8_t a = fu_request(&sim_fu, &e, HAL_GetTick(), &w);
    if (why) { *why = w; }
    if (a == FU_OK) { Pmr171UiApps_UpdateAsk(); }
    return a;
}
uint8_t Pmr171Update_Notice(uint8_t *why)
{
    const fu_env_t e = { 0 };
    uint8_t w = 0;
    const uint8_t a = fu_notice(&sim_fu, &e, HAL_GetTick(), &w);
    if (why) { *why = w; }
    if (a == FU_OK) { Pmr171UiApps_UpdateNotice(); }
    return a;
}
int Pmr171Update_Key(unsigned key, int is_long, int arg)
{
    (void)key; (void)is_long; (void)arg;
    if (!sim_fu.up) { return 0; }
    const fu_env_t e = { 0 };
    uint8_t w;
    (void)fu_key(&sim_fu, 0, &e, &w);
    Pmr171UiApps_Restore();
    return 1;
}
void Pmr171Update_Poll(void)
{
    const fu_env_t e = { 0 };
    uint8_t w;
    if (fu_notice_poll(&sim_fu, &e, HAL_GetTick(), &w) == FU_K_GO) { sim_fu_went++; Pmr171UiApps_Restore(); }
    else if (fu_poll(&sim_fu, HAL_GetTick())) { Pmr171UiApps_Restore(); }
}

/* pf2-fix: the settings page's free slots (uhsdr_flash.c is not linked here): room for a save, so the
 * autosave runs as it did before the check. */
#include "uhsdr_flash.h"
pmr171_autosave_t Pmr171Flash_AutoSave(uint32_t near, uint16_t (*count)(void), uint16_t (*save)(void))
{
    (void)near; (void)count;
    return save() == 0 ? PMR171_AUTOSAVE_OK : PMR171_AUTOSAVE_FAILED;
}

int Pmr171Flash_SaveTurns(uint16_t (*count)(void)) { (void)count; return 0; }   /* page-roll: never a page to turn over here */
int Pmr171Update_Moment(void) { return 2; }
/* store-v2 fix 5: settings saves batched between these; the sim has no store */
void Pmr171Flash_SaveBegin(void) { }
uint16_t Pmr171Flash_SaveEnd(void) { return 0u; }

/* smeter-fix: the S-meter offset lives in pmr171_rfpath_glue.c, which the sim does not build */
#include <stdint.h>
/* bandpath-fix: no LO and no band path in the sim. The follower sees no LO (0) and does nothing; the
 * key-up's band path check sees the TX frequency's, so a sim key-up goes on as before. */
uint32_t Pmr171Pll_LastHz(void);
uint32_t Pmr171Pll_LastHz(void) { return 0; }
/* the user's corrections and the squelch outside FM: their files aren't in the sim, the Settings rows are */
int32_t pmr171_user_rx_freq, pmr171_user_tx_freq, pmr171_user_volt, pmr171_user_dbm;
uint8_t pmr171_rxsql;
void Pmr171Pll_Again(void);
void Pmr171Pll_Again(void) {}
bool sim_sql_shut;   /* the sqlshut scene */
uint8_t Pmr171RxSql_Shut(void);
uint8_t Pmr171RxSql_Shut(void) { return sim_sql_shut; }
uint32_t Pmr171RfPath_AppliedHz(void);
uint32_t Pmr171RfPath_AppliedHz(void) { return df.tune_new; } /* the TX signal's, as the key-up check asks */
void Pmr171RfPath_NoteSignal(uint32_t hz);
void Pmr171RfPath_NoteSignal(uint32_t hz) { (void)hz; }
int Pmr171Hop_Running(void);
int Pmr171Hop_Running(void) { return 0; }
int32_t Pmr171RfPath_DbmOffset(void);
int32_t Pmr171RfPath_DbmOffset(void) { return -12; }

/* pmr171_about_glue.c, not built here: the calibration kept, a made-up MCU id */
uint8_t Pmr171About_Cal(void) { return 2; }   /* UA_CAL_KEPT */
void Pmr171About_Uid(uint32_t w[3]) { w[0] = 0x00390021u; w[1] = 0x3438510Au; w[2] = 0x30363630u; }

/* pmr171_gps_glue.c, not built here: the "gps" scene a made-up fix (the NMEA reference
 * place, JN58sc), moving at 41.4 km/h on 84.4 degrees; "gpsnone" no NMEA since the start */
#include "uiapps.h"
int sim_gps_fix;
int sim_gps_compass;   /* "gpscompass": the fix above, and the compass module at 270.5 degrees, tilted +2.5 and -1.4 */

/* pmr171_hop_glue.c, not built here: "hfssoff" the default rows with no key; "hfss" on, synced from the GPS pulse,
 * on its seventh channel; "hfssnosync" on with no sync, parked on the rendezvous channel; "hfsschan" on through ten
 * stored channels in order, with no key (M11). Made-up key id. */
int sim_hop;
void Pmr171Hop_Screen(struct ua_hop *h)
{
    memset(h, 0, sizeof *h);
    h->start_hz = 145000000u; h->end_hz = 145475000u; h->step_khz = 25; h->mem_first = 1; h->mem_last = 10;
    h->rate = 10; h->key_slot = 1;
    if (!sim_hop)
        return;
    h->on = h->running = 1; h->n = 20; h->key_ok = 1; h->key_id = 0x1A2Bu;
    if (sim_hop >= 2) { h->sync = UA_HS_SYNCED; h->src = UA_HSRC_GPS; h->ch = 6; h->hz = 145150000u; }
    else { h->sync = UA_HS_PARKED; h->parked = 1; h->ch = 12; h->hz = 145300000u; }
    if (sim_hop == 3) { h->set = 1; h->pattern = 1; h->n = 10; h->key_ok = 0; h->key_id = 0; }
}
const char *Pmr171Hop_Ui(int what) { (void)what; return NULL; }
void Pmr171Hop_Cat(uint8_t on) { (void)on; }
void Pmr171Gps_Screen(struct ua_gps *g)
{
    memset(g, 0, sizeof *g);
    g->line_age_ms = 0xFFFFFFFFu;
    g->sun = -1;
    if (sim_gps_compass) { g->compass = 1; g->compass_dd = 2705; g->attitude = 1; g->pitch_dd = 25; g->roll_dd = -14; }
    if (!sim_gps_fix)
        return;
    g->line_age_ms = 200u; g->fix = 1; g->sats = 9; g->flags = 0x1Fu;
    g->lat_e7 = 481173000; g->lon_e7 = 115166667; g->alt_dm = 5454; g->speed_dkmh = 414; g->course_dd = 844;
    g->year = 2026; g->month = 12; g->day = 7; g->utc_ok = 1; g->utc_ms = 12u * 3600000u + 35u * 60000u + 19000u;
    memcpy(g->grid, "JN58sc28", 9);
    g->sun = 0; g->rise_min = 6 * 60 + 51; g->set_min = 15 * 60 + 20;
}

/* pmr171_aprs_glue.c, not built here: "aprsnone" nothing heard, receive on, no fix; the others a full list of made-up
 * calls around a made-up position, two messages (one unread bulletin), a beacon every 10 minutes. */
#include "aprsapp.h"
int sim_aprs;
static aa_store_t sim_ast;
void sim_aprs_heard(void)
{
    const int32_t la = 45010000, lo = -75010000;
    aa_heard(&sim_ast, "N9NEW-1", &la, &lo, '/', '>', "new", "", 5200u);
}
void Pmr171Aprs_FrameRx(const uint8_t *f, uint16_t n) { (void)f; (void)n; }
void Pmr171Aprs_Screen(aa_screen_t *v)
{
    static const char *const cm[] = { "Mobile, monitoring 146.52", "", "Home station", "Digi on the hill", "Hiking the ridge" };
    static const char sym[] = { '>', '-', '-', '#', '[' };
    memset(v, 0, sizeof *v);
    aa_init(&sim_ast);
    v->st = &sim_ast; v->now = 5000; v->rx_on = 1;
    if (!sim_aprs) return;
    v->fix = 1; v->lat = 45000000; v->lon = -75000000; v->beacon_min = 10; v->beacon_sent = 1; v->beacon_ago = 200;
    for (unsigned i = 0; i < AA_STATIONS; i++)
    {
        char c[12];
        snprintf(c, sizeof c, "N%uCALL-%u", i % 10u, i % 16u);
        const int32_t la = 45000000 + (int32_t)(i * 37011u % 200000u) - 100000, lo = -75000000 + (int32_t)(i * 52973u % 300000u) - 150000;
        aa_heard(&sim_ast, c, i % 7u == 3u ? NULL : &la, &lo, i % 5u == 3u ? '\\' : '/', sym[i % 5u], cm[i % 5u],
                 i % 3u ? "WIDE1-1*,WIDE2-1" : "", 5000u - i * 47u);
    }
    aa_message(&sim_ast, "N2CALL-2", "N0CALL-9", "Are you on the net tonight?", "7", "N0CALL-9", 4100);
    aa_message(&sim_ast, "N3CALL-3", "BLN1", "Club meeting moved to Thursday", "", "N0CALL-9", 4800);
    sim_ast.msg[0].unread = 0;
}

/* settings-g11: the System rows' calls (pmr171_sat_glue.c, pmr171_chan_glue.c, pmr171_gps_glue.c and pmr171_eepromcal_glue.c are not built here) */
int sim_n_chan_import, sim_n_chan_sets;
uint8_t Pmr171Sat_On(void) { return 0; }
void Pmr171Sat_Menu(uint8_t on) { (void)on; }
int Pmr171Chan_ImportStock(void) { sim_n_chan_import++; return 1; }
void Pmr171Gps_StatusText(char *out, size_t n) { if (n) snprintf(out, n, "NO FIX"); }

/* menu-out-fix-3: the Settings rows menu-out-fix and menu-out-fix-2 added (broadcast FM, CW beacon, Koch trainer, the SAM PLL,
 * ALC decay and RTC calibration setters) call these; the panel simulator never runs the FM chip, the beacon or the trainer */
#include "pmr171_fm_glue.h"
#include "pmr171_cwtext_glue.h"
#include "pmr171_koch_glue.h"
uint16_t pmr171_fm_freq;
uint8_t pmr171_fm_vol;
pmr171_fm_result_t Pmr171Fm_Open(void) { return (pmr171_fm_result_t)0; }
void Pmr171Fm_Close(void) { }
void Pmr171Fm_SetFreq(uint16_t f) { pmr171_fm_freq = f; }
void Pmr171Fm_SetVol(uint8_t v) { pmr171_fm_vol = v; }
/* fmapp: the "radio" scene plays 101.1 MHz in stereo, RSSI 42, preset 3 stored on it (made-up values) */
uint16_t pmr171_fm_presets[PMR171_FM_PRESETS] = { 0, 0, 10110 };
void Pmr171Fm_Seek(int up) { (void)up; }
void Pmr171Fm_Screen(fa_screen_t *o)
{
    memset(o, 0, sizeof *o);
    o->open = 1; o->rssi = 42; o->stereo = 1; o->vol = 6; o->preset = -1;
    o->freq = 10110;
}
const char *Pmr171CwBeacon_Start(void) { return NULL; }
void Pmr171CwBeacon_Stop(void) { }
int Pmr171CwBeacon_Running(void) { return 0; }
const char *Pmr171Koch_Start(void) { return NULL; }
void Pmr171Koch_Stop(void) { }
int Pmr171Koch_Running(void) { return 0; }
void AudioDriver_SetSamPllParameters(void) { }
void AudioManagement_CalcALCDecay(void) { }
bool Rtc_SetPpm(int16_t ppm) { (void)ppm; return true; }

/* acall-2: A-CALL's glue (pmr171_acall_glue.c) is built in; the TEXT sender, the GPS and the TX refusal notes are not:
 * the sender takes every text at once and is never busy (the "acallrun" scene's run waits out its DELAY), no grid,
 * no GPS time, no refusal noted */
#include "pmr171_gps_glue.h"
#include "pmr171_txrefuse_glue.h"
volatile uint32_t pmr171_txr_count;
volatile uint8_t pmr171_txr_last;
volatile uint32_t pmr171_txpr_trip_count;   /* acall-trip: the protection glue's trip count, not built in either */
volatile uint8_t pmr171_txpr_trip_last;
int Pmr171CwText_Send(int port, uint8_t target, uint8_t flags, const uint8_t *text, uint16_t len)
{ (void)port; (void)target; (void)flags; (void)text; (void)len; return 0; }
void Pmr171CwText_Cancel(void) { }
int Pmr171CwText_Busy(void) { return 0; }
int Pmr171CwText_InQueue(void) { return 0; }
void Pmr171PttStop_TuneKeyUp(_Bool on) { (void)on; }   /* fix-368-3: no PTT in a scene */
/* page-roll: RadioManagement_TxStale: no flash erase holds a scene up, so nothing is dropped */
uint32_t Pmr171Flash_Erases(void) { return 0u; }
int Pmr171Cat_RxEmpty(void) { return 1; }
void Pmr171PttPin_Drop(void) { }
void Pmr171PttPin_Look(void) { }
void Pmr171Keys_Drop(void) { }
void CwGen_DropKeys(void) { }
void CatDriver_DropPtt(void) { }
_Bool Pmr171Hell_Keyed(void) { return 0; }
_Bool Pmr171Hell_ModeOk(void) { return pmr171_decoder == 4u && ts.dmod_mode == DEMOD_USB; }   /* the "acallhell" scene's */
_Bool Pmr171Olivia_Keyed(void) { return 0; }   /* tune-arms-auto */
int Pmr171Aprs_Holding(void) { return 0; }
int Pmr171Keyer_Holding(void) { return 0; }   /* refusal-ends-tune: the tuner glue's auto_source_held */
int Pmr171CwText_TakeDrop(void) { return 0; }
int Pmr171Gps_Grid(char *out, int chars) { if (chars > 0) out[0] = 0; return 0; }
int Pmr171Gps_UtcMs(uint32_t *ms) { (void)ms; return 0; }
/* musicapp: the "music" scene plays from a phone on family B, volume 9 (made-up values) */
uint8_t pmr171_music_end;
int Pmr171Bt_MusicOn(void) { return 1; }
uint8_t Pmr171Bt_Link(void) { return 1; }
int Pmr171Audio_Music(int open) { (void)open; return 0; }
int Pmr171Audio_MusicOn(void) { return 1; }
int Pmr171Audio_MusicWaiting(void) { return 0; }
int Pmr171Music_End(unsigned cause) { (void)cause; return 0; }
/* keyer-ui: the KEYER screen's reads; slot 1 received (listen only), slot 3 from elsewhere, a loop done */
uint32_t Pmr171Keyer_Ms(unsigned slot) { return slot == 0 ? 3200u : slot == 2 ? 2500u : 0u; }
uint8_t Pmr171Keyer_Src(unsigned slot) { return slot == 0 ? PMR171_KEYER_SRC_RX : slot == 2 ? PMR171_KEYER_SRC_OTHER : 0u; }
uint8_t Pmr171Keyer_State(void) { return KEYER_STOPPED; }
uint8_t Pmr171Keyer_Why(void) { return KEYER_WHY_CAP; }
unsigned Pmr171Keyer_Sends(void) { return 0u; }
int Pmr171Keyer_Playing(void) { return 0; }
int Pmr171Keyer_Recording(void) { return 0; }
uint8_t Pmr171Keyer_RecWhy(void) { return 0u; }
uint8_t Pmr171Keyer_Refused(void) { return 0u; }
void Pmr171Keyer_LoopSet(unsigned sends, uint32_t gap_ms) { (void)sends; (void)gap_ms; }
int Pmr171Keyer_RecStart(unsigned slot) { (void)slot; return KEYER_EBAD; }
uint32_t Pmr171Keyer_RecStop(void) { return 0u; }
int Pmr171Keyer_Play(unsigned slot) { (void)slot; return KEYER_EBAD; }
void Pmr171Keyer_PlayStop(void) {}
void Pmr171Keyer_Stop(void) {}
int Pmr171Keyer_Send(unsigned slot, unsigned loop) { (void)slot; (void)loop; return KEYER_EBAD; }
uint8_t Pmr171Bt_Family(void) { pmr171_bt_music_vol = 9; return 2; }
void Pmr171Cat_CalDrop(const volatile void *cell) { (void)cell; }   /* cat-cal-fields: no CAT here, so no value held */
void Pmr171Cat_SetSplit(int on) { (void)on; }   /* dead-keys: the SPLIT key calls it (pmr171_cat_glue.c); a no-op here, no scene presses SPLIT */

uint16_t pmr171_meter_scale = 100;   /* tx-meter */
/* usb-kbd: no USB keyboard in a scene; the usbkbd run has the real one (kbd.c) */
#include "pmr171_usbkbd_glue.h"
const char *Pmr171UsbKbd_Poll(void) { return NULL; }
