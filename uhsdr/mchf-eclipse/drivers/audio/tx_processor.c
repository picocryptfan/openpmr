/************************************************************************************
 **                                                                                 **
 **                                        UHSDR                                    **
 **               a powerful firmware for STM32 based SDR transceivers              **
 **                                                                                 **
 **---------------------------------------------------------------------------------**
 **                                                                                 **
 **  File name:                                                                     **
 **  Description:                                                                   **
 **  Last Modified:                                                                 **
 **  Licence:       GNU GPLv3                                                      **
 ************************************************************************************/
#include <assert.h>
#include <float.h>
#include "uhsdr_board.h"
#ifdef PMR171_BOARD
#include "pmr171_txcarrier_glue.h"
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
#include "pmr171_txswitch_glue.h"   // Pmr171VuBench_Last
#endif
#endif
#include "profiling.h"

#include "audio_driver.h"
#include "radio_management.h"
#include "audio_management.h" // only for AudioManagement_CalcALCDecay
#include "rtty.h"
#include "psk.h"
#include "freedv_uhsdr.h"
#include "freq_shift.h"
#include "cw_gen.h"

#include "usbd_audio_if.h"
#ifdef PMR171_BOARD
#include "../pmr171/pmr171_afx.h"
#include "../pmr171/pmr171_amlin_glue.h"
#endif


#include "filters.h"
#include "uhsdr_math.h"
#include "tx_processor.h"
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
#include "../pmr171/pmr171_aprs_glue.h"   // APRS_TX_LEVEL
int Pmr171Ft8_TxAudio(AudioSample_t *a, uint16_t n);   // pmr171_ft8_glue.c: 1 a send of ours
int Pmr171Aprs_TxAudio(float32_t *a, uint16_t n);      // pmr171_aprs_glue.c; an int, not bool: one type on both sides (pmr171_vox_glue.h)
int Pmr171Keyer_TxAudio(float32_t *a, uint16_t n);     // pmr171_keyer_glue.c
#endif
#include "fm_subaudible_tone_table.h"


#define IIR_TX_STATE_ARRAY_SIZE    (IIR_RXAUDIO_BLOCK_SIZE + IIR_RXAUDIO_NUM_STAGES_MAX)

// variables for TX IIR filter
static float32_t       iir_tx_state[IIR_TX_STATE_ARRAY_SIZE];
static arm_iir_lattice_instance_f32    IIR_TXFilter;


// variables for TX bass & treble adjustment IIR biquad filter
static arm_biquad_casd_df1_inst_f32 IIR_TX_biquad =
{
        .numStages = 3,
        .pCoeffs = (float32_t *)(float32_t [])
        {
            1,0,0,0,0,  1,0,0,0,0,  1,0,0,0,0
        }, // 3 x 5 = 15 coefficients

        .pState = (float32_t *)(float32_t [])
        {
            0,0,0,0,   0,0,0,0,   0,0,0,0
        } // 3 x 4 = 12 state variables
};

static float32_t   __MCHF_SPECIALMEM audio_delay_buffer    [AUDIO_DELAY_BUFSIZE];
static float32_t   fm_hpf_prev_a, fm_hpf_prev_b;   // FM's pre-emphasis

// fm-voice-width: FM's low-pass after the pre-emphasis, for what the compressors add above the voice: 6th order elliptic,
// 0.1 dB of ripple to 2.8 kHz, -4 dB at 3 kHz, 55 dB down from 4 kHz
#define FM_LPF_STAGES   3
static arm_biquad_casd_df1_inst_f32 fm_lpf =
{
        .numStages = FM_LPF_STAGES,
        .pCoeffs = (float32_t *)(float32_t [])
        {
            0.023833055f, -0.00533909351f, 0.023833055f, 1.65065122f, -0.693468332f,
            0.223201424f, -0.348508298f, 0.223201424f, 1.72285318f, -0.820747793f,
            0.504366696f, -0.867600858f, 0.504366696f, 1.8052516f, -0.946384132f
        },

        .pState = (float32_t [4 * FM_LPF_STAGES]) { 0 }
};
#ifdef USE_FREEDV
static bool        fdv_buffer_filled = false;      // FreeDV: enough frames wait for a start
volatile uint8_t   fdv_tail;                       // FreeDV: the over's end (freedv_uhsdr.h)
static uint8_t     fdv_rest;                       // blocks of silence sent behind its last sample
#endif
static void TxProcessor_LimiterClear(void);

/**
 * @brief Nothing of the over before, nor of what was received, is left where sound waits on its way out: the USB
 * buffer, the voice and Hilbert filters, the EQ, our compressor's gain, FM's pre-emphasis and low-pass, and FreeDV's
 * frames. A release comes in mid-sound, and what stayed went out at the next key-up (docs/reports/voice-limiter.md): the
 * Hilbert filter alone sent about 2.5 ms of it, at full level, in every voice mode (@aramder, #421)
 */
static void TxProcessor_SoundClear(void)
{
    UsbdAudio_TxRest();
    memset(iir_tx_state, 0, sizeof(iir_tx_state));
    memset(Fir_Tx_Hilbert_I.pState, 0, Fir_Tx_Hilbert_I.numTaps * sizeof(float32_t));   // over the numTaps - 1 it keeps
    memset(Fir_Tx_Hilbert_Q.pState, 0, Fir_Tx_Hilbert_Q.numTaps * sizeof(float32_t));
#if defined(PMR171_BOARD) && defined(PMR171_CAT)   // pmr171_afx.c is in the CAT list
    Pmr171Afx_TxRest();
#else
    memset(IIR_TX_biquad.pState, 0, 4 * IIR_TX_biquad.numStages * sizeof(float32_t));
#endif
    fm_hpf_prev_a = fm_hpf_prev_b = 0;
    memset(fm_lpf.pState, 0, 4 * FM_LPF_STAGES * sizeof(float32_t));
#ifdef USE_FREEDV
    fdv_buffer_filled = false;
    fdv_tail = FDV_TAIL_OFF;
    fdv_rest = 0;
    RingBuffer_ClearGetTail(&fdv_iq_rb);        // in RX the received I and Q
    RingBuffer_ClearPutHead(&fdv_audio_rb);     // in RX the decoded speech
    memset(Fir_TxFreeDV_Interpolate_I.pState, 0, Fir_TxFreeDV_Interpolate_I.numTaps * sizeof(float32_t));
    memset(Fir_TxFreeDV_Interpolate_Q.pState, 0, Fir_TxFreeDV_Interpolate_Q.numTaps * sizeof(float32_t));
#endif
}

/**
 * This runs the preparation directly before going into transmit (runs in interrupt!)
 * Keep as short as possible
 */
void TxProcessor_PrepareRun()
{
    arm_fill_f32(0, audio_delay_buffer, AUDIO_DELAY_BUFSIZE);
    TxProcessor_SoundClear();
    TxProcessor_LimiterClear();
    ads.alc_val = 1;    // here, not in the main loop (ui_driver.c): late there, it let spikes through on audio already running
#ifdef PMR171_BOARD
    Pmr171AmLin_Start();    // AM's own block and gain, and the carrier's rise
#endif
}

/**
 * Must be called before going into transmit with a given mode, sets up filters correctly for that mode.
 * @param dmod_mode
 */
void TxProcessor_Set(uint8_t dmod_mode)
{

    ads.tx_filter_adjusting++;        // disable TX filtering during adjustment
    float32_t coeffs[5];

#if defined(PMR171_BOARD) && defined(PMR171_CAT)   // pmr171_afx.c is in the CAT list
    // TX bass and treble are bands 0 and 1 of the five-band EQ (pmr171_afx.c), in place of IIR_TX_biquad
    (void)coeffs;
    (void)IIR_TX_biquad;
    Pmr171Afx_SetTx();
    Pmr171Afx_SetComp();   // our compressor's level (UHSDR's hold: AudioManagement_CalcTxCompLevel)
#else
    // coefficient calculation for TX bass & treble adjustment
    // the TX treble filter is in IIR_TX_biquad and works at 48000ksps
    AudioDriver_CalcHighShelf(coeffs, 1700, 0.9, ts.dsp.tx_treble_gain, AUDIO_SAMPLE_RATE);
    AudioDriver_SetBiquadCoeffs(&IIR_TX_biquad.pCoeffs[0],coeffs);

    // the TX bass filter is in IIR_TX_biquad and works at 48000 sample rate
    AudioDriver_CalcLowShelf(coeffs, 300, 0.7, ts.dsp.tx_bass_gain, AUDIO_SAMPLE_RATE);
    AudioDriver_SetBiquadCoeffs(&IIR_TX_biquad.pCoeffs[5],coeffs);
#endif

    // Init TX audio filter - Do so "manually" since built-in init functions don't work with CONST coefficients
    const arm_iir_lattice_instance_f32* IIR_TXFilterSelected_ptr;

    if(dmod_mode != DEMOD_FM)                           // not FM - use bandpass filter that restricts low and, stops at 2.7 kHz
    {
        switch(ts.tx_filter)
        {
        case TX_FILTER_BASS:
            IIR_TXFilterSelected_ptr = &IIR_TX_WIDE_BASS;
            break;
        case TX_FILTER_TENOR:
            IIR_TXFilterSelected_ptr = &IIR_TX_WIDE_TREBLE;
            break;
        default:
            IIR_TXFilterSelected_ptr = &IIR_TX_SOPRANO;
        }
    }
    else        // This is FM - use a filter with "better" lows and highs more appropriate for FM
    {
        IIR_TXFilterSelected_ptr = &IIR_TX_2k7_FM;
    }

    arm_iir_lattice_init_f32(&IIR_TXFilter,
            IIR_TXFilterSelected_ptr->numStages,       // number of stages
            IIR_TXFilterSelected_ptr->pkCoeffs, // point to reflection coefficients
            IIR_TXFilterSelected_ptr->pvCoeffs, // point to ladder coefficients
            IIR_TXFilter.pState = iir_tx_state,
            IIR_RXAUDIO_BLOCK_SIZE);

    AudioFilter_SetTxHilbertFIR();

    ads.tx_filter_adjusting--;        // enable TX filtering after adjustment
}

/**
 * One-time init of the FM modulator (transmission side)
 * @param fm
 */
static void TxProcessor_FM_Init(fm_conf_t* fm)
{
     fm->tone_burst_active = false;       // this is TRUE of the tone burst is actively being generated
     AudioManagement_CalcSubaudibleGenFreq(fm_subaudible_tone_table[ts.fm_subaudible_tone_gen_select]);        // TX load/set current FM subaudible tone settings for generation
     AudioManagement_LoadToneBurstMode(); // TX load/set tone burst frequency
}
/**
 * All one-time initialization goes here
 * The configuration has already been loaded
 */
void TxProcessor_Init()
{
    ads.alc_val = 1;            // init TX audio auto-level-control (ALC)
    AudioManagement_CalcTxCompLevel();      // calculate current settings for TX speech compressors

    // Initialize CW generator/keyer
    CwGen_Init(); // TX

    TxProcessor_FM_Init(&ads.fm_conf);
 }



#if defined(UI_BRD_OVI40)
/**
 * Used only on the OVI40, there is no way on the MCHF to add the sidetone.
 * should be called the last in the chain.
 * ( src buffer should be not cleared or tremendously modified by previous stages)
 */
static void TxProcessor_FillSideToneAudioBuffer(audio_block_t const src, AudioSample_t* const dst, int16_t blockSize, float32_t gain, bool is_signal_active )
{
    float32_t final_gain = is_signal_active == true ? (gain * AUDIO_BIT_SCALE_UP) : 0;
    for( uint32_t i = 0; i < blockSize; i++ )
    {
        // we don't need correctHalfWord here because the H7 & F7 processors
        // handled 32 bit I2S just fine
        dst[i].r = dst[i].l = (src[i] * final_gain);
    }
}
#endif

// own-gain: the watts on the screen, and in a WSPR beacon's message, are worked out with the TX compressor at its default, 2.
// With it OFF, or our own on, the same drive gave a quarter to a third of them. So what the radio makes itself (FT8, FT4,
// JS8, SSTV, Olivia and its kin, WSPR) always gets the default's gain and ALC decay (alc_params[2] in audio_management.c), and
// TUNE, which has no gain here, its decay. The user's setting is for voice and for an app's audio: here it is neither read
// nor changed. test_digsend compares them.
// digi-tx: plain DIGI too, whatever its source: its sound is data, so no TX EQ, compressor or voice ceiling either (test_digitx)
#define TX_OWN_GAIN         2.5f            // the levels in firmware/wattset/drivewin.c are read with it
#define TX_OWN_ALC_DECAY    3.1622777e-5f   // 10^-4.5, as AudioManagement_CalcALCDecay has it for a decay of 10
static bool tx_own;                         // this block is the radio's own, or plain DIGI's; set and read in the audio interrupt only

/**
 * @brief audio speech compressor (look-ahead type) by KA7OEI
 * @param buffer input (and output) buffer for audio samples
 * @param blockSize number of samples to process
 * @param gain_scaling scaling applied to buffer
 *
 */
static void TxProcessor_VoiceCompressor(audio_block_t a_block, int16_t blockSize, float gain_scaling)
{
    static uint32_t alc_delay_inbuf = 0, alc_delay_outbuf;
    const float32_t alc_decay = tx_own ? TX_OWN_ALC_DECAY : ads.alc_decay;

#if defined(PMR171_BOARD) && defined(PMR171_CAT)   // pmr171_afx.c is in the CAT list
    if (Pmr171Afx_UhsdrCompLevel(ts.tx_comp_level) > -1)   // 0 while our compressor is on and for OFF: the ALC always runs
#else
    if (ts.tx_comp_level > -1)
#endif
    {
        if(!ts.tune)        // do post-filter gain calculations if we are NOT in TUNE mode
        {
            // perform post-filter gain operation
            // this is part of the compression
            float32_t gain_calc = tx_own ? TX_OWN_GAIN : ((float32_t)ts.alc_tx_postfilt_gain_var)/2.0 +0.5 ;

            // get post-filter gain setting
            // offset it so that 2 = unity
            arm_scale_f32(a_block, gain_calc, a_block, blockSize);      // use optimized function to apply scaling to I/Q buffers
        }

        // Do ALC processing on audio buffer - look-ahead type by KA7OEI
        if (false)
        {
            arm_fill_f32(ALC_VAL_MAX * gain_scaling, adb.agc_valbuf, blockSize);
        }
        else
        {
            for(uint16_t i = 0; i < blockSize; i++)
            {
                // perform ALC on post-filtered audio (You will notice the striking similarity to the AGC code!)

                // calculate current level by scaling it with ALC value
                float32_t alc_var = fabsf(a_block[i] * ads.alc_val)/ALC_KNEE - 1.0; // calculate difference between ALC value and "knee" value
                if(alc_var < 0)     // is audio below ALC "knee" value?
                {
                    // alc_var is a negative value, so the resulting expression is negative
                    // but we want to increase the alc_val -> we subtract it
                    ads.alc_val -= ads.alc_val * alc_decay * alc_var;   // (ALC DECAY) Yes - Increase gain slowly
                }
                else
                {
                    // alc_var is a positive value
                    ads.alc_val -= ads.alc_val * ALC_ATTACK * alc_var;  // Fast attack to increase gain
                    if(ads.alc_val < ALC_VAL_MIN)   // Prevent zero or "negative" gain values
                    {
                        ads.alc_val = ALC_VAL_MIN;
                    }
                }
                if(ads.alc_val > ALC_VAL_MAX)   // limit to fixed values within the code
                {
                    ads.alc_val = ALC_VAL_MAX;
                }

                adb.agc_valbuf[i] = (ads.alc_val * gain_scaling);   // store in "running" ALC history buffer for later application to audio data
            }
        }

        // Delay the post-ALC audio slightly so that the ALC's "attack" will very slightly lead the audio being acted upon by the ALC.
        // This eliminates a "click" that can occur when a very strong signal appears due to the ALC lag.  The delay is adjusted based on
        // decimation rate so that it is constant for all settings.

        // Update the in/out pointers to the ALC delay buffer
        alc_delay_inbuf += blockSize;
        alc_delay_outbuf = alc_delay_inbuf + blockSize;
        alc_delay_inbuf %= AUDIO_DELAY_BUFSIZE;
        alc_delay_outbuf %= AUDIO_DELAY_BUFSIZE;

        arm_copy_f32(a_block, &audio_delay_buffer[alc_delay_inbuf], blockSize);  // put new data into the delay buffer
        arm_copy_f32(&audio_delay_buffer[alc_delay_outbuf], a_block, blockSize); // take old data out of the delay buffer

        arm_mult_f32(a_block, adb.agc_valbuf, a_block, blockSize);        // Apply ALC gain corrections to TX audio channels
    }
}



/**
 * Runs the morse keyer input handling for digital mode text input, generates "sidetone".
 *
 * @param a_blocks output audio signal
 * @param blockSize number of samples to generate
 */
static void TxProcessor_CwInputForDigitalModes(audio_block_t* a_blocks, uint16_t blockSize)
{
    // remove noise if no CW is keyed
    memset ( a_blocks[1], 0, sizeof( a_blocks[1][0]) * blockSize );
    if ( ts.cw_keyer_mode != CW_KEYER_MODE_STRAIGHT )
    {
        CwGen_Process ( a_blocks[1], a_blocks[1], blockSize );
#if defined(UI_BRD_OVI40)
        /*
         * We are scaling down RTTY and BPSK "tone" do not shadow CW sidetone
         * CW tone should has more volume than RTTY and BPSK
         */
        // FIXME if we leave two signals together, level of RTTY should be adjusted somehow.
        // now it's scaled down to really low level.
        arm_scale_f32 ( a_blocks[0], 0.05, a_blocks[0], blockSize );
        arm_add_f32 ( a_blocks[0], a_blocks[1], a_blocks[0], blockSize );
#endif // UI_BRD_OVI40
    }
}

// digiq: the most a sample's envelope may be, 1 the step's drive. The computer's own I and Q: that drive, no more. All
// else: speech in SSB peaks at up to 1.58 (the Hilbert filter's envelope), and cutting it lower widens it
// (test_digsend). FreeDV's rare peaks, to about 2.3, are cut to it. At the 0.55 drive ceiling 1.6 is 0.88 of the DAC's full scale
#define TX_PEAK_MAX_USB_IQ  1.0f
#define TX_PEAK_MAX         1.6f

// voice-limiter: the ceiling before that one, held without cutting (docs/reports/voice-limiter.md). 1 is the step's
// drive, as above. The voice's is a variable, for a power set in watts to give its own; the figure is what the 80 m cap
// and the watts count for SSB (eepromcal.h). Our own FT8, JS8, SSTV and Olivia sends would peak at up to 1.17: they are
// held to the same figure, whatever the voice's variable says, so a send's peak is the power set
#define TX_CEILING_SENDS    1.037f
volatile float32_t tx_voice_ceiling = TX_CEILING_VOICE;

#define TX_LIM_BOX          49                      // the gain is smoothed by two running means of this many samples
#define TX_LIM_DELAY        (2 * (TX_LIM_BOX - 1))  // so the audio waits this long for it: 96 samples, 2 ms
#define TX_LIM_HOLD         (TX_LIM_DELAY + 1)      // and a cut is held this long, so that every mean over it holds it whole
#define TX_LIM_RING         128                     // a power of two over TX_LIM_HOLD
#define TX_LIM_ONE          (1u << 20)              // a cut to nothing; TX_LIM_BOX squared times this fits 32 bits
#define TX_LIM_FM           (-1.0f)                 // tx_lim.scaling while FM has it: no mode's gain

static struct
{
    float32_t i[TX_LIM_DELAY], q[TX_LIM_DELAY];     // the audio waiting
    uint32_t cut[TX_LIM_RING], until[TX_LIM_RING];  // the cuts that still count, each smaller than the one before
    uint32_t head, tail;
    uint32_t box1[TX_LIM_BOX], box2[TX_LIM_BOX], sum1, sum2;   // whole numbers: the sums never drift, and no cut is exactly 0
    uint32_t now;
    uint16_t at, box_at;
    float32_t scaling;
    bool used;
} tx_lim;

/**
 * @brief Nothing of the audio before is left in the limiter: at a key-up, muted, and in a mode it is not for
 */
static void TxProcessor_LimiterClear(void)
{
    if (tx_lim.used)
    {
        memset(&tx_lim, 0, sizeof(tx_lim));
    }
}

/**
 * @brief The limiter's gain for the sample that entered TX_LIM_DELAY ago
 * @param cut what the sample entering now needs, TX_LIM_ONE all of it
 */
static inline float32_t TxProcessor_LimiterGain(const uint32_t cut)
{
    // the deepest cut of the last TX_LIM_HOLD samples
    while (tx_lim.head != tx_lim.tail && tx_lim.cut[(tx_lim.head - 1) % TX_LIM_RING] <= cut)
    {
        tx_lim.head--;
    }
    if (cut != 0)
    {
        tx_lim.cut[tx_lim.head % TX_LIM_RING] = cut;
        tx_lim.until[tx_lim.head % TX_LIM_RING] = tx_lim.now + TX_LIM_HOLD;
        tx_lim.head++;
    }
    if (tx_lim.head != tx_lim.tail && tx_lim.until[tx_lim.tail % TX_LIM_RING] == tx_lim.now)
    {
        tx_lim.tail++;
    }
    tx_lim.now++;
    const uint32_t held = tx_lim.head != tx_lim.tail ? tx_lim.cut[tx_lim.tail % TX_LIM_RING] : 0;

    // its mean, twice
    tx_lim.sum1 += held - tx_lim.box1[tx_lim.box_at];
    tx_lim.box1[tx_lim.box_at] = held;
    tx_lim.sum2 += tx_lim.sum1 - tx_lim.box2[tx_lim.box_at];
    tx_lim.box2[tx_lim.box_at] = tx_lim.sum1;
    tx_lim.box_at = tx_lim.box_at + 1 < TX_LIM_BOX ? tx_lim.box_at + 1 : 0;

    return 1.0f - (float32_t)tx_lim.sum2 * (1.0f / ((float32_t)TX_LIM_ONE * TX_LIM_BOX * TX_LIM_BOX));
}

/**
 * @brief Look-ahead limiter: no sample's envelope over the ceiling, by a gain that comes down before the peak and goes
 * up after it slowly enough to stay out of the channels beside. Under the ceiling the audio is as it was, 2 ms later.
 * NaN, infinity or a number too big to square goes out as silence and moves no gain.
 *
 * @param iq_buf_p the modulated I and Q
 * @param scaling the mode's gain, still to be applied
 * @param ceiling the most, 1 the step's drive
 * @param blockSize number of samples
 */
static void TxProcessor_Limiter(iq_buffer_t* iq_buf_p, const float32_t scaling, const float32_t ceiling, const uint16_t blockSize)
{
    const float32_t peak = ceiling * 32768.0f / scaling;
    const float32_t peak_sq = peak * peak;

    if (tx_lim.scaling != scaling)  // another mode's audio is at another level
    {
        TxProcessor_LimiterClear();
        tx_lim.scaling = scaling;
        tx_lim.used = true;
    }

    for (int k = 0; k < blockSize; k++)
    {
        float32_t i_val = iq_buf_p->i_buffer[k], q_val = iq_buf_p->q_buffer[k];
        const float32_t mag_sq = i_val * i_val + q_val * q_val;
        uint32_t cut = 0;

        if (!(mag_sq <= peak_sq))   // so written, NaN comes in here too
        {
            if (mag_sq <= FLT_MAX)
            {
                cut = TX_LIM_ONE - (uint32_t)(peak / sqrtf(mag_sq) * TX_LIM_ONE);
            }
            else
            {
                i_val = q_val = 0;
            }
        }

        const float32_t gain = TxProcessor_LimiterGain(cut);

        iq_buf_p->i_buffer[k] = tx_lim.i[tx_lim.at] * gain;
        iq_buf_p->q_buffer[k] = tx_lim.q[tx_lim.at] * gain;
        tx_lim.i[tx_lim.at] = i_val;
        tx_lim.q[tx_lim.at] = q_val;
        tx_lim.at = tx_lim.at + 1 < TX_LIM_DELAY ? tx_lim.at + 1 : 0;
    }
}

/**
 * @brief FM's look-ahead limiter, on what sets the frequency, after the pre-emphasis: no sample of the voice over peak.
 * The gain is the one above, so what it adds stays beside the voice. The tones wait with the voice and are added after
 * the gain, so the voice never moves a sub-tone. Under the peak the voice is as it was, 2 ms later.
 *
 * @param audio the pre-emphasized voice, and out: the voice and the tones
 * @param tones the sub-tone or tone burst
 * @param peak what the tones leave of the deviation
 * @param blockSize number of samples
 */
static void TxProcessor_FmLimiter(float32_t* audio, const float32_t* tones, const float32_t peak, const uint16_t blockSize)
{
    if (tx_lim.scaling != TX_LIM_FM)    // another mode's audio waits there
    {
        TxProcessor_LimiterClear();
        tx_lim.scaling = TX_LIM_FM;
        tx_lim.used = true;
    }

    for (int k = 0; k < blockSize; k++)
    {
        float32_t val = audio[k];
        const float32_t mag = fabsf(val);
        uint32_t cut = 0;

        if (!(mag <= peak))     // so written, NaN comes in here too
        {
            if (mag <= FLT_MAX)
            {
                cut = TX_LIM_ONE - (uint32_t)(peak / mag * TX_LIM_ONE);
            }
            else
            {
                val = 0;
            }
        }

        audio[k] = tx_lim.i[tx_lim.at] * TxProcessor_LimiterGain(cut) + tx_lim.q[tx_lim.at];
        tx_lim.i[tx_lim.at] = val;
        tx_lim.q[tx_lim.at] = tones[k];
        tx_lim.at = tx_lim.at + 1 < TX_LIM_DELAY ? tx_lim.at + 1 : 0;
    }
}

/**
 * @brief The last word on the level, for every mode and source: no sample's envelope over peak_max times the step's
 * drive. One over it is scaled down, I and Q alike, so a steady carrier only gets weaker; NaN, infinity or a number
 * too big to square is silence. (digiq)
 *
 * @param iq_buf_p the modulated I and Q
 * @param scaling the mode's gain, still to be applied
 * @param peak_max TX_PEAK_MAX or TX_PEAK_MAX_USB_IQ
 * @param blockSize number of samples
 */
static void TxProcessor_LimitPeak(iq_buffer_t* iq_buf_p, const float32_t scaling, const float32_t peak_max, const uint16_t blockSize)
{
    const float32_t peak = peak_max * 32768.0f / scaling;
    const float32_t peak_sq = peak * peak;

    for (int i = 0; i < blockSize; i++)
    {
        const float32_t i_val = iq_buf_p->i_buffer[i], q_val = iq_buf_p->q_buffer[i];
        const float32_t mag_sq = i_val * i_val + q_val * q_val;

        if (!(mag_sq <= peak_sq))   // so written, NaN comes in here too
        {
            const float32_t k = mag_sq <= FLT_MAX ? peak / sqrtf(mag_sq) : 0;
            iq_buf_p->i_buffer[i] = k > 0 ? i_val * k : 0;
            iq_buf_p->q_buffer[i] = k > 0 ? q_val * k : 0;
        }
    }
}

/**
 * @brief Equalize based on band and simultaneously apply I/Q gain AND phase adjustments
 * The input is IQ data in the adb.iq.i_buffer and adb.iq.q_buffer
 *
 * @param dst output buffer for generated IQ audio samples
 * @param blockSize number of samples (input/output)
 * @param swap i and q buffers meaning
 * @param scaling gain applied to the samples before conversion to integer data
 *
 */
static void TxProcessor_IqFinalProcessing(float32_t scaling, bool swap, iq_buffer_t* iq_buf_p, IqSample_t* const dst, const uint16_t blockSize)
{
    int16_t trans_idx;

    // the drive ceiling holds here too, whoever wrote the factor; NaN is no drive
    const float32_t factor = ts.tx_power_factor;
    const float32_t drive = factor > (float32_t)TX_POWER_FACTOR_MAX_INTERNAL ? (float32_t)TX_POWER_FACTOR_MAX_INTERNAL : factor > 0 ? factor : 0;

    scaling *= IQ_BIT_SCALE_UP;
    // this aligns resulting signal with 16 or 32 bit width integer MSB, see comment in
    // the first part of AudioDriver_RxProcessor

    if (RadioManagement_IsTxAtZeroIF(ts.dmod_mode, ts.digital_mode) || ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF)
    {
        trans_idx = IQ_TRANS_OFF;
    }
    else
    {
        trans_idx = IQ_TRANS_ON;
    }

    float32_t *final_i_buffer, *final_q_buffer;

    float32_t final_i_gain = drive * ts.tx_adj_gain_var[trans_idx].i * scaling;
    float32_t final_q_gain = drive * ts.tx_adj_gain_var[trans_idx].q * scaling;

    // Output I and Q as stereo data
    if(swap == false)               // the resulting iq is "identical" to the original iq
    {
        final_i_buffer = iq_buf_p->i_buffer;
        final_q_buffer = iq_buf_p->q_buffer;
    }
    else        // the resulting output is mirrored at the center frequency (e.g. a signal 7 khz above center will be then 7khz below center AND mirrored, i.e. switch sidebands if it is not symmetrical)
    {
        final_i_buffer = iq_buf_p->q_buffer;
        final_q_buffer = iq_buf_p->i_buffer;
    }

    // this is the IQ gain / amplitude adjustment
    arm_scale_f32(final_i_buffer, final_i_gain, final_i_buffer, blockSize);
    arm_scale_f32(final_q_buffer, final_q_gain, final_q_buffer, blockSize);

    // this is the IQ phase adjustment
    AudioDriver_IQPhaseAdjust(ts.txrx_mode, final_i_buffer, final_q_buffer,blockSize);
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    Pmr171VuBench_Last(final_i_buffer, final_q_buffer, blockSize, 32768.0f * IQ_BIT_SCALE_UP);     // the bench image alone: after the balance, nothing follows it
#endif
    for(int i = 0; i < blockSize; i++)
    {
        // Prepare data for DAC
        dst[i].l = I2S_correctHalfWord(final_i_buffer[i]); // save left channel
        dst[i].r = I2S_correctHalfWord(final_q_buffer[i]); // save right channel
    }

}

/**
 * Fills the analog buffer with data from DMA buffer or USB or tune signal generator, depending on the TRX settings
 *
 * @param a_buffer audio output buffer
 * @param src  input samples from DMA buffer
 * @param blockSize audio input block size
 */
static void TxProcessor_AudioBufferFill(audio_block_t a_block, AudioSample_t * const src, int16_t blockSize)
{
    const uint8_t tx_audio_source = TX_SOURCE_NOW;


    if(ts.tune)     // TUNE mode?  If so, generate tone so we can adjust TX IQ phase and gain
    {
        softdds_runIQ(a_block, a_block, blockSize);     // load audio buffer with the tone - DDS produces quadrature channels, but we need only one
    }
    else
    {
        float32_t           gain_calc;

        switch(tx_audio_source)
        {
        case TX_AUDIO_LINEIN_L:
        case TX_AUDIO_LINEIN_R:      // Are we in LINE IN mode?
        {
            gain_calc = LINE_IN_GAIN_RESCALE;           // Yes - fixed gain scaling for line input - the rest is done in hardware
        }
        break;
        case TX_AUDIO_MIC:
        {
            gain_calc = ts.tx_mic_gain_mult;     // We are in MIC In mode:  Calculate Microphone gain
            gain_calc /= MIC_GAIN_RESCALE;       // rescale microphone gain to a reasonable range
	    if(ts.tx_mic_boost > 0)
	    { // value is either 14 dB (g=25.1) or 0 dB (g=1) right now
	      gain_calc += 25.1;
	    }
        }
        break;
        case TX_AUDIO_DIG:
        {
            gain_calc = 1; // since we later scale audio down, we need to scale it up here
        }
        break;
        default:
        {
            gain_calc = 1;
        }
        }

        gain_calc *= AUDIO_BIT_SCALE_DOWN;

        if(tx_audio_source == TX_AUDIO_LINEIN_R)         // Are we in LINE IN RIGHT CHANNEL mode?
        {
            // audio buffer with right sample channel
            for(int i = 0; i < blockSize; i++)
            {
                a_block[i] = I2S_correctHalfWord(src[i].r);
            }
        } else {
            // audio buffer with left sample channel
            for(int i = 0; i < blockSize; i++)
            {
                a_block[i] = I2S_correctHalfWord(src[i].l);
            }
        }

        if (gain_calc != 1.0)
        {
            arm_scale_f32(a_block, gain_calc, a_block, blockSize);  // apply gain
        }

        ads.peak_audio = Math_absmax(a_block, blockSize);
    }
}

/**
 * Filters audio before IQ is generated from
 *
 * @param do_bandpass Run a bandwidth limiting (2.7k) bandpass on the signal
 * @param do_bass_treble Run voice bass and treble adjustments
 * @param inBlock input audio
 * @param outBlock output audio, may be identical to input
 * @param blockSize number of samples to process
 */
static void TxProcessor_FilterAudio(bool do_bandpass, bool do_bass_treble, float32_t* inBlock, float32_t* outBlock, const uint16_t blockSize)
{
    if (do_bandpass)
    {
        arm_iir_lattice_f32(&IIR_TXFilter, inBlock, outBlock, blockSize);
    }

    // if the filters are being adjusted, we simply skip them for that brief period
    if (do_bass_treble && ads.tx_filter_adjusting == false)
    {
        // biquad filter for bass & treble --> NOT enabled when using USB Audio (eg. for Digimodes)
#if defined(PMR171_BOARD) && defined(PMR171_CAT)   // pmr171_afx.c is in the CAT list
        Pmr171Afx_TxEq(outBlock, blockSize);   // the five-band TX EQ
#else
        arm_biquad_cascade_df1_f32 (&IIR_TX_biquad, outBlock,outBlock, blockSize);
#endif
    }
}

/**
 * Runs extraction, filtering and voice compression on audio input, outputs the analog samples ready for modulation, useful for voice modes
 *
 * @param a_buffer audio output buffer
 * @param src  input samples from DMA buffer
 * @param blockSize audio input block size
 * @param gain is applied to output data in order to provide properly scaled input for more
 * @param runFilter shall the audio voice bandpass filter be applied
 */
static void TxProcessor_PrepareVoice(audio_block_t a_buffer, AudioSample_t* src, size_t blockSize, float32_t gain, bool runFilter)
{
    TxProcessor_AudioBufferFill(a_buffer, src,blockSize);
#if defined(PMR171_BOARD) && defined(PMR171_CAT) && !defined(PMR171_RX_ONLY)
    // a voice keyer clip replaces the mic here, so the TX EQ, the compressor and the ALC run on it as on the mic
    if (!ts.tune && Pmr171Keyer_TxAudio(a_buffer, (uint16_t)blockSize))
    {
        ads.peak_audio = Math_absmax(a_buffer, blockSize);
    }
#endif

    if (!ts.tune)
    {
        const bool voice = ts.tx_audio_source != TX_AUDIO_DIG && !tx_own;
        TxProcessor_FilterAudio(runFilter, voice, a_buffer, a_buffer, blockSize);
#if defined(PMR171_BOARD) && defined(PMR171_CAT)   // pmr171_afx.c is in the CAT list
        if (voice)
        {
            Pmr171Afx_TxComp(a_buffer, blockSize);   // our compressor, between the EQ and UHSDR's ALC; not on data
        }
#endif
    }

    TxProcessor_VoiceCompressor(a_buffer, blockSize, gain);  // Do the TX ALC and speech compression/processing
}

/**
 *
 * takes audio samples in adb.a_buffer[0] and
 * produces SSB in adb.iq.i_buffer/adb.iq.q_buffer which is then
 * transferred into the DMA buffers after final processing
 * audio samples should filtered before passed in here if necessary
 *
 * @param a_block       audio input buffer (not changed)
 * @param iq_buf        iq output buffer
 * @param blockSize     size of iq / audio buffers
 * @param translate_freq signed frequency shift in Hertz
 * @param is_lsb        is the input to be translated into lsb or usb
 * @return always true, to indicate permanent signal generation
 */

static bool TxProcessor_SSB(audio_block_t a_block, iq_buffer_t* iq_buf_p, const uint16_t blockSize, const int32_t translate_freq, const bool is_lsb)
{
    bool retval = false;

    if ( ads.tx_filter_adjusting == 0 )         // disable TX filtering during adjustment
    {
        // This is a phase-added 0-90 degree Hilbert transformer that also does low-pass and high-pass filtering
        // to the transmitted audio.  As noted above, it "clobbers" the low end, which is why we made up for it with the above filter.
        // + 0 deg to I data
        // depending if we want to do LSB or USB we swap the filters
        arm_fir_instance_f32* i_filter = is_lsb? &Fir_Tx_Hilbert_Q : &Fir_Tx_Hilbert_I;
        arm_fir_instance_f32* q_filter = is_lsb? &Fir_Tx_Hilbert_I : &Fir_Tx_Hilbert_Q;

        arm_fir_f32(i_filter, a_block, iq_buf_p->i_buffer, blockSize);
        arm_fir_f32(q_filter, a_block, iq_buf_p->q_buffer, blockSize);

        if(translate_freq != 0)
        {
            FreqShift(iq_buf_p->i_buffer, iq_buf_p->q_buffer, blockSize, translate_freq);
        }
        retval = true;
    }
    return retval;
}

//
// FM Modulator parameters
#define FM_TX_HPF_ALPHA     0.05            // For FM modulator:  "Alpha" (high-pass) factor to pre-emphasis

// NOTE:  FM_MOD_SCALING_2K5 is rescaled (doubled) for 5 kHz deviation, as are modulation factors for subaudible tones and tone burst

#define FM_MOD_SCALING_2K5      16              // For FM modulator:  Scaling factor for NCO, after all processing, to achieve 2.5 kHz with a 1 kHz tone
#define FM_MOD_SCALING  FM_MOD_SCALING_2K5      // For FM modulator - system deviation
#define FM_MOD_AMPLITUDE_SCALING    0.875       // For FM modulator:  Scaling factor for output of modulator to set proper output power

// this value represents 2*PI, here 16 bit. It must be a power of two!
// Otherwise a simpel shift does not work as conversion
#define FM_MOD_ACC_BITS 16
#define FM_MOD_ACC_MAX_VALUE (1 << FM_MOD_ACC_BITS)

// this is the generic formula for the conversion from the accumulator to the
// table index
// #define FM_MOD_ACC_DIV (FM_MOD_ACC_MAX_VALUE/DDS_TBL_SIZE)
// but we simply state how many bits to shift to the right
#define FM_MOD_DDS_ACC_SHIFT   (FM_MOD_ACC_BITS-DDS_TBL_BITS)

//
// For subaudible and burst:  FM Tone word calculation:  freq / (sample rate/2^24) => freq / (IQ_SAMPLE_RATE/16777216) => freq * 349.52533333
//
#define FM_SUBAUDIBLE_TONE_AMPLITUDE_SCALING    0.00045 // Scaling factor for subaudible tone modulation - not pre-emphasized -to produce approx +/- 300 Hz deviation in 2.5kHz mode


#define FM_TONE_BURST_AMPLITUDE_SCALING (FM_MOD_SCALING/4266.0) // scale tone modulation (which is NOT pre-emphasized) for approx. 2/3rds of system modulation; fm_mod_mult comes once, with the audio's

#define FM_ALC_GAIN_CORRECTION  0.95

// fm-voice-width: the FM setting's deviation is the most that goes out, voice and tones together (docs/reports/fm-voice-width.md)
#define FM_HZ_PER_UNIT      ((float32_t)FM_MOD_SCALING * IQ_SAMPLE_RATE / FM_MOD_ACC_MAX_VALUE)   // Hz for 1 in a_blocks[1], in narrow FM; twice in wide
#define FM_DEV_PEAK         (2500.0f / FM_HZ_PER_UNIT)      // the setting's deviation in a_blocks[1], in narrow and wide alike
#define FM_TONE_PEAK        32767.0f    // DDS_TABLE's

#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
// packet-bench: own packet's peak deviation, Hz, the same for 1200 and 2200 Hz: no pre-emphasis. The FM setting is its limit, and a
// sub-tone sent with it comes off that: 3 kHz in wide FM, 2.5 kHz in narrow, less the tone's
#define FM_PACKET_DEV_HZ    3000.0f
#endif

/**
 * Runs FM modulation on audio input signal, including sub tone and tone burst generation. This signal is correctly shifted away from center frequency by the receive frequency shift both by absolute value and direction
 * Audio sidetone is stored in a_block
 *
 * @param a_blocks      audio input buffer, a_blocks[0] is input audio (not changed), a_blocks[1] is filled with processed audio
 * @param iq_buf        iq output buffer
 * @param blockSize     size of iq / audio buffers
 * @param translate_freq signed frequency shift value in Hertz
 * @param packet        a_blocks[0] is own packet's tones, APRS_TX_LEVEL at their peak: sent flat at FM_PACKET_DEV_HZ, no tone burst with them
 * @return always true, to indicate permanent signal generation
 */
static bool TxProcessor_FM(audio_block_t* a_blocks,  iq_buffer_t* iq_buf_p, uint16_t blockSize, const int32_t translate_freq, const bool packet)
{
    static uint32_t fm_mod_accum = 0;

    // Fill I and Q buffers with left channel(same as right)
    const float32_t fm_mod_mult = RadioManagement_FmDevIs5khz() ? 2 : 1;

    const bool tone_burst = ads.fm_conf.tone_burst_active && !packet;

    // tone generation using the NCO (a.k.a. DDS) method: the tone burst ("whistle-up") or, without one, the subaudible tone
    float32_t* const tones = iq_buf_p->q_buffer;    // only borrowed: the modulator below fills it
    float32_t tone_scaling = 0;
    arm_fill_f32(0, tones, blockSize);
    if (tone_burst)
    {
        tone_scaling = FM_TONE_BURST_AMPLITUDE_SCALING;
        softdds_addSingleTone(&ads.fm_conf.tone_burst_dds, tones, blockSize, tone_scaling);
    }
    else if (ads.fm_conf.subaudible_tone_gen_freq > 0)
    {
        tone_scaling = FM_SUBAUDIBLE_TONE_AMPLITUDE_SCALING * fm_mod_mult;
        softdds_addSingleTone(&ads.fm_conf.subaudible_tone_dds, tones, blockSize, tone_scaling);
    }
    const float32_t room = FM_DEV_PEAK - FM_TONE_PEAK * tone_scaling;   // for the voice or the packet

#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
    if (packet)
    {
        const float32_t flat = FM_PACKET_DEV_HZ / (FM_HZ_PER_UNIT * fm_mod_mult);
        arm_scale_f32(a_blocks[0], (room < flat ? room : flat) / APRS_TX_LEVEL, a_blocks[1], blockSize);
        arm_add_f32(a_blocks[1], tones, a_blocks[1], blockSize);
        fm_hpf_prev_a = fm_hpf_prev_b = 0;
    }
    else
#endif
    {
        // Do differentiating high-pass filter to provide 6dB/octave pre-emphasis - which also removes any DC component!
        for(int i = 0; i < blockSize; i++)
        {
            float32_t a = a_blocks[0][i];

            fm_hpf_prev_b = FM_TX_HPF_ALPHA * (fm_hpf_prev_b + a - fm_hpf_prev_a);    // do differentiation

            fm_hpf_prev_a = a;     // save "[n-1] samples for next iteration

            a_blocks[1][i] = fm_hpf_prev_b;    // save differentiated data in audio buffer
        }

        // the compressors' harmonics, up to 24 kHz and lifted too, would take the deviation from the voice
        arm_biquad_cascade_df1_f32(&fm_lpf, a_blocks[1], a_blocks[1], blockSize);

        // the pre-emphasis lifts a loud high tone to twice the setting's deviation and more, and a filter overshoots, so
        // the limit comes last
        TxProcessor_FmLimiter(a_blocks[1], tones, room, blockSize);
    }
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    if (Pmr171VuBench_Bare())       // the bench image alone: its oscillator under the dial carries no sound and no tone
    {
        arm_fill_f32(0, a_blocks[1], blockSize);
    }
#endif

    // do audio frequency modulation using the NCO (a.k.a. DDS) method, carrier at selected shift.
    // Audio is in "a", the result being quadrature FM in "i" and "q".

    uint32_t fm_freq_mod_word = (FM_MOD_ACC_MAX_VALUE * abs(translate_freq))/IQ_SAMPLE_RATE;

    // we swap i and q buffers if we want a negative frequency shift
    float32_t* i_buffer = translate_freq < 0 ? iq_buf_p->q_buffer : iq_buf_p->i_buffer;
    float32_t* q_buffer = translate_freq < 0 ? iq_buf_p->i_buffer : iq_buf_p->q_buffer;

    for(int i = 0; i < blockSize; i++)
    {
        // Calculate next sample
        fm_mod_accum    += fm_freq_mod_word + (a_blocks[1][i] * FM_MOD_SCALING * fm_mod_mult);   // change frequency using scaled audio
        fm_mod_accum    %= FM_MOD_ACC_MAX_VALUE;             // limit to 64k range

        uint32_t fm_mod_idx = fm_mod_accum >> FM_MOD_DDS_ACC_SHIFT; // this value must be in valid table index range by construction
        i_buffer[i] = DDS_TABLE[fm_mod_idx];

        // do 90 degree shifted signal for Q
        q_buffer[i] = DDS_TABLE[softdds_phase_shift90(fm_mod_idx)];
    }

    return true;
}

#ifdef USE_FREEDV

/**
 * Runs FreeDV modulation on audio input signal. This signal is correctly shifted away from center frequency by the receive frequency shift both by absolute value and direction
 *
 * @param a_block       audio input buffer (not changed)
 * @param iq_buf        iq output buffer
 * @param blockSize     size of iq / audio buffers
 * @return true unless buffer underrun from the FreeDV generation occurs
 */
static bool TxProcessor_FreeDV (audio_block_t a_block, iq_buffer_t* iq_buf_p, int16_t blockSize)
{
    // Freedv DL2FW
    static int16_t modulus_Decimate = 0;
    static int16_t modulus_Interpolate = 0;

    const int32_t factor_Decimate = IQ_SAMPLE_RATE/8000; // 6x @ 48ksps
    const int32_t factor_Interpolate = AUDIO_SAMPLE_RATE/8000; // 6x @ 48ksps

    bool retval = false;

    // depending on the side band setting we switch the iq buffers accordingly to achieve the right sideband
#ifdef PMR171_BOARD
    const bool is_lsb = RadioManagement_LSBActive(ts.dmod_mode) != (Pmr171TxCarrier_InvertSb() != 0);  // fdv-mend: as SSB, RTTY and PSK
#else
    bool is_lsb = RadioManagement_LSBActive(ts.dmod_mode);
#endif
    float32_t* i_buffer = is_lsb ? iq_buf_p->i_buffer : iq_buf_p->q_buffer;
    float32_t* q_buffer = is_lsb ? iq_buf_p->q_buffer : iq_buf_p->i_buffer;


    // we assume the 48khz voice signal in a_buffer has been preprocessed by a decimation filter
    // BEFORE we decimate !
    // for decimation-by-6 the stopband frequency is 48/6*2 = 4kHz

    // DOWNSAMPLING
    for (int k = 0; k < blockSize; k++)
    {
        if (modulus_Decimate == 0 && fdv_tail == FDV_TAIL_OFF)  //every 6th sample has to be catched -> downsampling by 6; none after the release
        {
            int16_t sample = ((int32_t)a_block[k])/4;
            RingBuffer_PutSamples(&fdv_audio_rb,&sample,1);
        }

        // increment and wrap
        modulus_Decimate++;
        if (modulus_Decimate == factor_Decimate)
        {
            modulus_Decimate = 0;
        }
    }


    // we wait for at least two frames being processed until we start transmitting
    // we could switch to frame plus 1 block to minimize delay
    const bool over_ends = fdv_tail >= FDV_TAIL_SEND;       // nothing more comes from the coder: what waits goes out, then silence
    int32_t waiting = RingBuffer_GetData(&fdv_iq_rb);
    if (fdv_buffer_filled == false && waiting > FreeDV_Iq_Get_FrameLen())
    {
        fdv_buffer_filled = true;
    }
    if (fdv_tail == FDV_TAIL_SEND && waiting == 0 && ++fdv_rest >= FDV_TAIL_REST)
    {
        fdv_tail = FDV_TAIL_SENT;
    }

    if (over_ends || (fdv_buffer_filled == true && waiting >= (modulus_Interpolate == 1?5:6)))
    {
        // Best thing here would be to use the arm_fir_decimate function! Why?
        // --> we need phase linear filters, because we have to filter I & Q and preserve their phase relationship
        // IIR filters are power saving, but they do not care about phase, so useless at this point
        // FIR filters are phase linear, but need processor power
        // so we now use the decimation function that upsamples like the code below, BUT at the same time filters
        // (and the routine knows that it does not have to multiply with 0 while filtering: if we do upsampling and subsequent
        // filtering, the filter does not know that and multiplies with zero 5 out of six times --> very inefficient)
        // BUT: we cannot use the ARM function, because decimation factor (6) has to be an integer divide of
        // block size (which is 32 in our case --> 32 / 6 = non-integer!)

        // UPSAMPLING [by hand]
        for (int j = 0; j < blockSize; j++) //  now we are doing upsampling by 6
        {
            if (modulus_Interpolate == 0) // put in sample pair
            {
                fdv_iq_rb_item_t sample = { 0, 0 };
                if (waiting > 0)
                {
                    RingBuffer_GetSamples(&fdv_iq_rb, &sample, 1);
                    waiting--;
                }
                i_buffer[j] = sample.real;
                q_buffer[j] = sample.imag;
            }
            else // in 5 of 6 cases just stuff in zeros = zero-padding / zero-stuffing
            {
                i_buffer[j] = 0;
                q_buffer[j] = 0;
            }

            // increment and wrap
            modulus_Interpolate++;
            if (modulus_Interpolate == factor_Interpolate)
            {
                modulus_Interpolate = 0;
            }
        }

        // Add interpolation filter here to suppress alias frequencies
        // we are upsampling from 8kHz to 48kHz, so we have to suppress all frequencies below 4kHz
        // our FreeDV signal is centred at 1500Hz ??? and is 1250Hz broad,
        // so a lowpass filter with cutoff frequency 2400Hz should be fine!

        // INTERPOLATION FILTER [after the interpolation has taken place]
        // the samples are now in adb.iq.i_buffer and adb.iq.q_buffer, so lets filter them
        if ( ads.tx_filter_adjusting == 0 )
        {
            // disable TX filtering during adjustment
            arm_fir_f32(&Fir_TxFreeDV_Interpolate_I, i_buffer, i_buffer,blockSize);
            arm_fir_f32(&Fir_TxFreeDV_Interpolate_Q, q_buffer, q_buffer, blockSize);
            retval = true; // yes, we have a signal
        }
    }
    else
    {
        profileEvent(FreeDVTXUnderrun);
        fdv_buffer_filled = false;
    }

    return retval;
}
#endif


#if defined(OBSOLETE_AM_SIDEBAND_CODE)
/***
 * takes the I Q input buffers containing the I Q audio for a single AM sideband and returns the IQ sideband
 * in the i/q input buffers given as argument.
 */
static void TxProcessor_AMSideband(float32_t* i_buffer, float32_t* q_buffer,  const int16_t blockSize) {

    // generate AM carrier by applying a "DC bias" to the audio
    arm_offset_f32(i_buffer, AM_CARRIER_LEVEL, i_buffer, blockSize);
    arm_offset_f32(q_buffer, (-1 * AM_CARRIER_LEVEL), q_buffer, blockSize);

}
#endif

/**
 * Generates AM signal. This signal is correctly shifted away from center frequency by the receive frequency shift both by absolute value and direction
 * Audio sidetone is stored in a_block
 *
 * @param a_block       audio input buffer, overwritten with processed audio
 * @param iq_buf        iq output buffer
 * @param blockSize     size of iq / audio buffers
 * @param translate_freq signed frequency shift value in Hertz
 * @return always true, to indicate permanent signal generation
 */
static bool TxProcessor_AM(audio_block_t a_block, iq_buffer_t* iq_buf,  uint16_t blockSize, const int32_t translate_freq)
{
    bool retval = false;

    if ( ads.tx_filter_adjusting == 0 )         // disable TX filtering during adjustment
    {
        //
        // Apply the TX equalization filtering:  This "flattens" the audio
        // prior to being applied to the Hilbert transformer as well as added low-pass filtering.
        // It does this by applying a "peak" to the bottom end to compensate for the roll-off caused by the Hilbert
        // and then a gradual roll-off toward the high end.  The net result is a very flat (to better than 1dB) response
        // over the 275-2500 Hz range.
        //
        //
        // This is a phase-added 0-90 degree Hilbert transformer that also does low-pass and high-pass filtering
        // to the transmitted audio.  As noted above, it "clobbers" the low end, which is why we made up for it with the above filter.
        // Apply transformation AND audio filtering to buffer data
        //
        // + 0 deg to I data
        // AudioDriver_delay_f32((arm_fir_instance_f32 *)&FIR_I_TX,(float32_t *)(a_buffer),(float32_t *)(adb.iq.i_buffer),blockSize);

        arm_fir_f32(&Fir_Tx_Hilbert_I, a_block, iq_buf->i_buffer, blockSize);
        // - 90 deg to Q data
        arm_fir_f32(&Fir_Tx_Hilbert_Q, a_block, iq_buf->q_buffer, blockSize);


#if defined(OBSOLETE_AM_SIDEBAND_CODE)
        // COMMENT:  It would be trivial to add the option of generating AM with just a single (Upper or Lower) sideband since we are generating the two, separately anyway
        // and putting them back together!  [KA7OEI]

        // temporary buffers;
        float32_t  i2_buffer[blockSize];
        float32_t  q2_buffer[blockSize];


        arm_negate_f32(iq_buf->i_buffer, q2_buffer, blockSize); // this becomes the q buffer for the upper  sideband
        arm_negate_f32(iq_buf->q_buffer, i2_buffer, blockSize); // this becomes the i buffer for the upper  sideband


        // now generate LSB AM sideband signal
        AudioDriver_TxProcessorAMSideband(iq_buf->i_buffer, iq_buf->q_buffer, blockSize);
        // i/q now contain the LSB AM signal

        // now generate USB AM sideband signal
        AudioDriver_TxProcessorAMSideband(i2_buffer, q2_buffer, blockSize);
        arm_add_f32(i2_buffer, iq_buf->i_buffer, iq_buf->i_buffer,blockSize);
        arm_add_f32(q2_buffer, iq_buf->q_buffer, iq_buf->q_buffer,blockSize);
#elif defined(PMR171_BOARD)
        // am-bench: the audio, 1 being 100 %, limited and turned into the drive that gives the envelope at the antenna
        // (firmware/amlin), 1 the step's own; then the carrier with it, on I and Q as UHSDR's
        float32_t am[blockSize];
        for (size_t idx = 0; idx < blockSize; idx++)
        {
            am[idx] = (iq_buf->i_buffer[idx] - iq_buf->q_buffer[idx]) * AM_MOD_SCALE;
        }
        Pmr171AmLin_Block(am, blockSize);
        for (size_t idx = 0; idx < blockSize; idx++)
        {
            iq_buf->i_buffer[idx] = am[idx] * AM_DRIVE_SCALE;
            iq_buf->q_buffer[idx] = -iq_buf->i_buffer[idx];
        }
#else
        // in place generation of both AM sidebands
        for (size_t idx = 0; idx < blockSize; idx++)
        {
            float32_t i_am = (iq_buf->i_buffer[idx] - iq_buf->q_buffer[idx]) + (2 * AM_CARRIER_LEVEL);
            float32_t q_am = (iq_buf->q_buffer[idx] - iq_buf->i_buffer[idx]) - (2 * AM_CARRIER_LEVEL);

            iq_buf->i_buffer[idx] = i_am;
            iq_buf->q_buffer[idx] = q_am;
        }
#endif

        // apply correct translate mode
        FreqShift(iq_buf->i_buffer, iq_buf->q_buffer, blockSize, translate_freq);

        retval = true;
    }

    return retval;
}

/**
 * Generates RTTY signal. This signal is sideband correct and around center frequency, i.e. no frequency shift is applied.
 * Audio sidetone is stored in a_block
 *
 * @param a_block       sidetone audio output buffer
 * @param iq_buf        iq computation buffer
 * @param blockSize     size of iq / audio buffers
 * @return always true, to indicate permanent signal generation
 */
static bool TxProcessor_Rtty(audio_block_t a_block, iq_buffer_t* iq_buf_p, uint16_t blockSize)
{

    for (uint16_t idx =0; idx < blockSize; idx++)
    {
        a_block[idx] = Rtty_Modulator_GenSample();
    }
    TxProcessor_FilterAudio(true, false, a_block, a_block, blockSize);
#ifdef PMR171_BOARD
    TxProcessor_SSB(a_block, iq_buf_p, blockSize, 0, ts.digi_lsb != (Pmr171TxCarrier_InvertSb() != 0)); // txc-fm-digi: as SSB
#else
    TxProcessor_SSB(a_block, iq_buf_p, blockSize, 0, ts.digi_lsb);
#endif

    return true;
}

/**
 * Generates BPSK signal. This signal is sideband correct and around center frequency, i.e. no frequency shift is applied.
 * Audio sidetone is stored in a_block
 *
 * @param a_block       sidetone audio output buffer
 * @param iq_buf        iq computation buffer
 * @param blockSize     size of iq / audio buffers
 * @return always true, to indicate permanent signal generation
 */
static bool TxProcessor_Psk(audio_block_t a_block, iq_buffer_t* iq_buf_p, uint16_t blockSize)
{

    for (uint16_t idx = 0; idx < blockSize; idx++)
    {
        a_block[idx] = Psk_Modulator_GenSample();
    }

    TxProcessor_FilterAudio(true,false, a_block, a_block, blockSize);
#ifdef PMR171_BOARD
    TxProcessor_SSB(a_block, iq_buf_p, blockSize, 0, ts.digi_lsb != (Pmr171TxCarrier_InvertSb() != 0)); // txc-fm-digi: as SSB
#else
    TxProcessor_SSB(a_block, iq_buf_p, blockSize, 0, ts.digi_lsb);
#endif

    return true;
}

/**
 * Generates CW signal. This signal is sideband correct and around center frequency, i.e. no frequency shift is applied.
 * Audio sidetone is stored in a_block
 *
 * @param a_block       sidetone audio output buffer
 * @param iq_buf        iq computation buffer
 * @param blockSize     size of iq / audio buffers
 * @return signal active, if the CW generator produced samples (otherwise we have a break and should "transmit" silence
 */
static bool TxProcessor_CW(audio_block_t a_block, iq_buffer_t* iq_buf_p, uint16_t blockSize)
{
    bool signal_active = false;

    bool is_lsb = RadioManagement_LSBActive(ts.dmod_mode);

    float32_t* i_buffer = is_lsb ? iq_buf_p->i_buffer : iq_buf_p->q_buffer;
    float32_t* q_buffer = is_lsb ? iq_buf_p->q_buffer : iq_buf_p->i_buffer;

    if (ts.tune)
    {
        softdds_runIQ(i_buffer, q_buffer, blockSize);      // generate tone/modulation for TUNE
        // Equalize based on band and simultaneously apply I/Q gain & phase adjustments
        signal_active = true;
    }
    else
    {
#ifdef PMR171_BOARD
        signal_active = CwGen_ProcessTx(i_buffer, q_buffer, a_block, blockSize);
        // cw-key-memory: the audio block's tone goes with the hand, the IQ's up to a key-up's time later
#else
        signal_active = CwGen_Process(i_buffer, q_buffer, blockSize);
        // Generate CW tone if necessary
#endif
    }

#ifdef PMR171_BOARD
    if (ts.tune == false)
    {
        // the audio block is done
    }
    else
#endif
    if (signal_active)
    {
        arm_copy_f32(i_buffer, a_block, blockSize); // we copy the audio to the audio_buffer
        // used for sidetone (on UI_BRD_OVI40) and USB audio out (all devices)
    }
    else
    {
        memset ( a_block, 0, sizeof( a_block[0]) * blockSize );
    }

#ifdef PMR171_BOARD
    // cw-fix (docs/reports/cw-pitch.md, cw-fix.md): off zero IF the CW envelope goes out on a carrier at the
    // translate frequency, where FM and SSB's carrier go, whatever the pitch; CLK2 follows (txc_si_offset) and the
    // carrier lands on the dial. The audio block above keeps the tone at the pitch.
    // fix-130-2: the block is Pmr171TxCarrier_CwTx, so test_txc_glue compiles it
    Pmr171TxCarrier_CwTx(iq_buf_p->i_buffer, iq_buf_p->q_buffer, blockSize, signal_active, ts.dmod_mode, ts.digital_mode);
#endif

    return signal_active;
}


void TxProcessor_Run(AudioSample_t * const srcCodec, IqSample_t * const dst, AudioSample_t * const audioDst, uint16_t blockSize, bool external_mute)
{

    /*
     * Theory of operation:
     *  1. Audio processing modes Input:
     *     - (voice) modes requiring some kind of external audio input get that input depending on the settings from the audio codec or the USB audio
     *     - process the audio with filters
     *
     *  2. Data processing modes Input:
     *     - data comes either from cw paddle input or usb keyboard (depending on the mode) buffer
     *
     *  3. Modulation
     *       - produce modulated iq data with a known frequency shift, and correct sideband (if applicable)
     *
     *  4. Output
     *      - depending on the settings and mode and device capabilities, a sidetone is being generated
     *      - sidetone and iq data is being copied to varios "output channels" (audio, USB audio, ... )
     *      - final iq processing places the real transmission data in the DMA buffer for the codec
     */

    // this code (for now) assumes the delivered srcCodec/srcUSB block matches the required IQ blockSize
    assert(AUDIO_BLOCK_SIZE == IQ_BLOCK_SIZE);


    // we copy volatile variables which are used multiple times to local consts to let the compiler do its optimization magic
    // since we are in an interrupt, no one will change these anyway
    // shaved off a few bytes of code
    const uint8_t dmod_mode = ts.dmod_mode;
    const uint8_t tx_audio_source = TX_SOURCE_NOW;    // digi-usb: never the microphone in plain DIGI
    const uint8_t tune = ts.tune;
    const int32_t iq_freq_mode = ts.iq_freq_mode;
    const bool digi = dmod_mode == DEMOD_DIGI && !ts.dvmode;    // plain DIGI: no codec of the radio's own
    AudioSample_t srcUSB[blockSize];
    AudioSample_t * const src = (tx_audio_source == TX_AUDIO_DIG || tx_audio_source == TX_AUDIO_DIGIQ) ? srcUSB : srcCodec;

    float32_t iq_gain_comp = 1.0; // some modes require a gain compensation of the generate IQ data in order to have same power level

    float32_t peak_max = TX_PEAK_MAX;
    bool limited = false;       // a mode for the limiter
    bool fm_limited = false;    // FM's voice, which has its own (TxProcessor_FmLimiter)
    bool own_send = false;      // our own FT8, FT4, JS8, SSTV, Olivia or WSPR

    bool signal_active = false; // unless this is set to true, zero output will be generated


    // tx_param_t tx_param = { .iq_scaling = 1.0, .iq_swap = false };

    // If source is digital usb in, pull from USB buffer, discard line or mic audio and
    // let the normal processing happen
    if (tx_audio_source == TX_AUDIO_DIG || tx_audio_source == TX_AUDIO_DIGIQ)
    {
        // audio sample rate must match the sample rate of USB audio if we read from USB
        assert(tx_audio_source != TX_AUDIO_DIG || AUDIO_SAMPLE_RATE == USBD_AUDIO_FREQ);

        // iq sample rate must match the sample rate of USB IQ audio if we read from USB
        assert(tx_audio_source != TX_AUDIO_DIGIQ || IQ_SAMPLE_RATE == USBD_AUDIO_FREQ);

        UsbdAudio_FillTxBuffer(srcUSB,blockSize);
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
        own_send = Pmr171Ft8_TxAudio(srcUSB, blockSize) != 0;   // a send of ours replaces the USB audio
#endif
    }

    tx_own = own_send || tune || digi;

    if (external_mute)
    {
#ifdef PMR171_BOARD
        (void)CwGen_Keep(adb.iq_buf.i_buffer, adb.iq_buf.q_buffer, blockSize); // cw-key-memory: TX's first blocks; the IQ is cleared below
#endif
    }
    else if (tx_audio_source == TX_AUDIO_DIGIQ && dmod_mode != DEMOD_CW && !tune && !is_demod_psk())
    {

        // If in CW mode or Tune  DIQ audio input is ignored
        // Output I and Q as stereo, fill buffer
        for(int i = 0; i < blockSize; i++)                  // Copy to single buffer
        {
            // digiq: 32-bit samples to the 16-bit scale every mode's I and Q have here; the final gain takes them up again
            adb.iq_buf.i_buffer[i] = I2S_correctHalfWord(src[i].l) * (float32_t)AUDIO_BIT_SCALE_DOWN;
            adb.iq_buf.q_buffer[i] = I2S_correctHalfWord(src[i].r) * (float32_t)AUDIO_BIT_SCALE_DOWN;
        }
        peak_max = TX_PEAK_MAX_USB_IQ;
        signal_active = true;
    }
    else if (ts.dvmode == true)
    {
        switch(ts.digital_mode)
        {
#ifdef USE_FREEDV
        case DigitalMode_FreeDV:
            TxProcessor_PrepareVoice(adb.a_buffer[0], src, blockSize, SSB_ALC_GAIN_CORRECTION, true);
            signal_active = TxProcessor_FreeDV(adb.a_buffer[0], &adb.iq_buf, blockSize);
            iq_gain_comp = FREEDV_GAIN_COMP;
            limited = true;
            break;
#endif
        case DigitalMode_RTTY:
            signal_active = TxProcessor_Rtty(adb.a_buffer[0], &adb.iq_buf, blockSize);
            TxProcessor_CwInputForDigitalModes(adb.a_buffer, blockSize);
            iq_gain_comp = SSB_GAIN_COMP;
            break;
        case DigitalMode_BPSK:
            signal_active = TxProcessor_Psk(adb.a_buffer[0], &adb.iq_buf, blockSize);
            TxProcessor_CwInputForDigitalModes(adb.a_buffer, blockSize);
            iq_gain_comp = 1.0;
            break;
        }
    }
    else if(dmod_mode == DEMOD_CW || ts.cw_text_entry)
    {
        signal_active = TxProcessor_CW(adb.a_buffer[0], &adb.iq_buf, blockSize);
    }
    else if(is_ssb(dmod_mode) || digi)     // digi-tx: plain DIGI had no branch: it keyed and sent nothing
    {
        bool runFilter = (ts.flags1 & FLAGS1_SSB_TX_FILTER_DISABLE) == false;
        TxProcessor_PrepareVoice(adb.a_buffer[0], src, blockSize, SSB_ALC_GAIN_CORRECTION, runFilter);
#ifdef PMR171_BOARD
        // tx-review-5 finding 1: a plain exciter and the BK4819's mirror: the sideband inverted (txc_invert_sb)
        const bool ssb_lsb = RadioManagement_LSBActive(dmod_mode) != (Pmr171TxCarrier_InvertSb() != 0);
#else
        const bool ssb_lsb = RadioManagement_LSBActive(dmod_mode);
#endif
        signal_active = TxProcessor_SSB(adb.a_buffer[0], &adb.iq_buf, blockSize, AudioDriver_GetTranslateFreq(), ssb_lsb);
        iq_gain_comp = SSB_GAIN_COMP;
        limited = true;
    }
    else if(dmod_mode == DEMOD_AM)
    {
        //  is frequency translation active (No AM possible unless in frequency translate mode!)
        if (ts.iq_freq_mode)
        {
            bool runFilter = (ts.flags1 & FLAGS1_AM_TX_FILTER_DISABLE) == false;
            TxProcessor_PrepareVoice(adb.a_buffer[0], src, blockSize, AM_ALC_GAIN_CORRECTION, runFilter);
            signal_active = TxProcessor_AM(adb.a_buffer[0], &adb.iq_buf, blockSize, AudioDriver_GetTranslateFreq());
            iq_gain_comp = AM_GAIN_COMP;
            limited = true;
        }
    }
    else if(dmod_mode == DEMOD_FM)
    {
        //  is frequency translation active (No FM possible unless in frequency translate mode!)
        if (iq_freq_mode)
        {
            bool packet = false;
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
            // own packet replaces the audio of every source but USB I/Q, which never comes here (APRS doesn't start there). The modulator sets its deviation
            // (FM_PACKET_DEV_HZ), so nothing else runs on it: not the TX filter, whose gain differs between the tones, the source's gain, the EQ, the compressors or the ALC
            packet = !tune && Pmr171Aprs_TxAudio(adb.a_buffer[0], blockSize);
            if (packet)
            {
                ads.peak_audio = Math_absmax(adb.a_buffer[0], blockSize);
            }
            else
#endif
            {
                TxProcessor_PrepareVoice(adb.a_buffer[0], src, blockSize, FM_ALC_GAIN_CORRECTION, true);
            }
            signal_active = TxProcessor_FM(adb.a_buffer, &adb.iq_buf, blockSize, AudioDriver_GetTranslateFreq(), packet);
            iq_gain_comp = FM_MOD_AMPLITUDE_SCALING;
            fm_limited = !packet;   // a packet doesn't wait in it
        }
    }

    if (signal_active == false  || external_mute )
    {
        memset(adb.iq_buf.i_buffer,0,blockSize*sizeof(adb.iq_buf.i_buffer[0]));
        memset(adb.iq_buf.q_buffer,0,blockSize*sizeof(adb.iq_buf.q_buffer[0]));
     }

#ifdef UI_BRD_OVI40
    // we code the sidetone to the audio codec, since we have one for audio and one for iq
    TxProcessor_FillSideToneAudioBuffer( adb.a_buffer[0], audioDst, blockSize, 0.1, signal_active && RadioManagement_UsesTxSidetone());
#endif

    switch (ts.stream_tx_audio)
    {
    case STREAM_TX_AUDIO_OFF:
        // no usb output if not streaming tx output
        break;
    case STREAM_TX_AUDIO_GENIQ:
        for(int i = 0; i < blockSize; i++)
        {

            // we collect our I/Q samples for USB transmission if TX_AUDIO_DIGIQ
            UsbdAudio_PutSample(adb.iq_buf.q_buffer[i]);
            UsbdAudio_PutSample(adb.iq_buf.i_buffer[i]);
        }
        break;
    case STREAM_TX_AUDIO_SRC:
        for(int i = 0; i < blockSize; i++)
        {
            // Native sample format to USB 16 bit format
            // scale down 32bit to 16bit USB audio (if using 32bits)
            // on F4 only:
            // back convert the weird format the F4 wants us to deliver 32bit I2S in (mixed endian)
            UsbdAudio_PutSample(I2S_AudioSample_2_Int16(src[i].r));
            UsbdAudio_PutSample(I2S_AudioSample_2_Int16(src[i].l));
        }
        break;
    case STREAM_TX_AUDIO_FILT:
        for(int i = 0; i < blockSize; i++)
        {
            // we collect our I/Q samples for USB transmission if TX_AUDIO_DIG
            // Certain modulation modes will use both buffers, hence we send out both
            // normally only the left buffer is of interest (adb.a_buffer[1]) goes there)
            UsbdAudio_PutSample(adb.a_buffer[0][i]);
            UsbdAudio_PutSample(adb.a_buffer[1][i]);
        }
    }

    // voice-limiter: voice, USB sound, FreeDV and AM, once they have their final shape. Muted, limited is false: nothing waits in it
    if (limited && !tune)
    {
        const float32_t set = tx_voice_ceiling;
        const float32_t voice = set >= 0.1f && set <= TX_PEAK_MAX ? set : TX_CEILING_VOICE;     // NaN is not
        TxProcessor_Limiter(&adb.iq_buf, iq_gain_comp, own_send || digi ? TX_CEILING_SENDS : voice, blockSize);
    }
    else if (!fm_limited)
    {
        TxProcessor_LimiterClear();
    }

    TxProcessor_LimitPeak(&adb.iq_buf, iq_gain_comp, peak_max, blockSize);   // before the I/Q trims: after them it would undo their balance

#ifdef PMR171_BOARD
    Pmr171TxCarrier_Curve(adb.iq_buf.i_buffer, adb.iq_buf.q_buffer, blockSize, iq_gain_comp / 32768.0f);     // vu-2m-next: 2 m, the modes with no steady carrier
#endif
    // now do the final processing including adjusting the IQ according to the calibration data
    TxProcessor_IqFinalProcessing(iq_gain_comp, false, &adb.iq_buf, dst, blockSize);

    if (ts.stream_tx_audio == STREAM_TX_AUDIO_DIGIQ)
    {
        for(int i = 0; i < blockSize; i++)
        {
            // Native sample format to USB 16 bit format
            // we collect our I/Q samples for USB transmission if TX_AUDIO_DIGIQ
            UsbdAudio_PutSample(I2S_IqSample_2_Int16(dst[i].r));
            UsbdAudio_PutSample(I2S_IqSample_2_Int16(dst[i].l));
        }
    }
}
