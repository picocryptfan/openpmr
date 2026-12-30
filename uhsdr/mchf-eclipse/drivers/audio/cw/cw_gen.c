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
 **  Licence:		GNU GPLv3                                                          **
 ************************************************************************************/

// ----------------------------------------------------------------------------
// re-implemented from:
// https://www.wrbishop.com/ham/arduino-iambic-keyer-and-side-tone-generator/
// by Steven T. Elliott
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
//
// Major changes to improve CW edge smoothing
//
// 28.01.2017	hb9ewy
// - Blackman-Harris smoothing for minimal sidelobes
//   See: https://en.wikipedia.org/wiki/Window_function
// - CW_SMOOTH_TBL_SIZE=128 and cw_smooth_len=2 to remove spurious at +/- 3 kHz
// - Avoid clipping of smoothed edges and cw spike after signal
//   by improved timing
//
// Open issues
// - in internal keyer pause between dits and dots is too long
//   Not changes as issue had not been reported yet
// - Try interpolation with smoothing table to use less RAM
// ----------------------------------------------------------------------------

// Common
#include "assert.h"
#include "uhsdr_board.h"
#include "radio_management.h"
#include "softdds.h"
#include "cw_gen.h"
#include "cat_driver.h"
#include "ui_driver.h"
#include "uhsdr_digi_buffer.h"
#ifdef PMR171_BOARD
#include "pmr171_txrefuse_glue.h"
#include "pmr171_vox_glue.h"
#endif
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
#include "pmr171_cwtext_glue.h"
#include "pmr171_pttpin_glue.h"
/* Typed CW from the app (pmr171_cwtext_glue.c): its key on the straight-key path, as CAT keys it.
 * text_k: -1 not sending, 0 key up, 1 key down; text_path: the straight path until the key and the
 * break timer are done. */
static int text_k = -1;
static bool text_path;
static bool text_fed;    /* the keyer's element is a button's text's, not the hand's */
/* fix-368-4: RTTY and PSK, where the keyer types into the queue and only the PTT handler ends an over */
static volatile uint32_t tap;    /* CW_DIT_L, CW_DAH_L: a paddle pressed while the keyer doesn't run (the key-up): its element is sent */
static volatile bool tapped;     /* a paddle pressed since the over's end */
static bool over_ends;           /* the over has ended, TX not yet off: the mic's PTT is no dah for the next one */
static bool keep_next;           /* the handler's own switch to receive: what was keyed since that end stays */
static bool text_tone;   /* DFCW's dash tone is on the DDS */
#define CW_TEXT_DOWN (text_k > 0)
#define CW_TEXT_HOLD (text_k >= 0)   /* the send holds TX through its gaps */
#else
#define CW_TEXT_DOWN false
#define CW_TEXT_HOLD false
#endif

// States
#define CW_IDLE             0
#define CW_DIT_CHECK        1
#define CW_DAH_CHECK        3
#define CW_KEY_DOWN         4
#define CW_KEY_UP           5
#define CW_PAUSE            6
#define CW_WAIT             7
#define CW_HAND             8   // bug: a dash as long as the paddle is held

#define CW_DIT_L            0x01
#define CW_DAH_L            0x02
#define CW_DIT_PROC         0x04
#define CW_END_PROC         0x10

#define CW_SMOOTH_LEN       2	// with sm_table size of 128 -> 2 => ~5.3ms for edges, ~ 9 steps of 0.66 ms,
// 1 => 2.7ms , 5 steps of 0.66ms required.
// 3 => 8ms, 13 steps
#define CW_SMOOTH_STEPS		9	// 1 step = 0.6ms; 13 for 8ms, 9 for 5.4 ms, for internal keyer


typedef struct PaddleState
{
	// State machine and port states
	uint32_t   port_state;
	uint32_t   cw_state;

	// Element duration
	int32_t   dit_time;
	int32_t   dah_time;
	int32_t   pause_time;
	int32_t   space_time;

	// Timers
	int32_t   key_timer;
	int32_t   break_timer;
	int32_t   space_timer;

	// Key clicks smoothing table current ptr
	uint32_t   sm_tbl_ptr;

	uint32_t   ultim;
	uint32_t   gap_take; // ultimatic: the paddle a tap in this gap counts from

	uint32_t   cw_char;
	uint32_t   sending_char;

	/* bug: the presses of the dah paddle not sent yet, the one being sent first: the blocks each was down, and whether it
	 * was let go. A press inside a dit or its gap waits for that gap's end and is then sent at its full length. */
	struct { uint32_t n; bool up; } hand[2];
	uint32_t   hand_sent;   // blocks of the dash on the air
	uint32_t   hand_rest;   // a contact's bounce as it opens: no press in it
	int32_t    letter_timer;   // the hand's gap is a letter's only from two dits on
} PaddleState;

// Public paddle state
PaddleState  ps;

#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
#define CW_TEXT_FED text_fed
#else
#define CW_TEXT_FED (ts.cw_text_entry)
#endif

static void   CwGen_HandClear(void);
static bool   CwGen_Keyer( float32_t* i_buffer, float32_t* q_buffer, uint32_t size, bool text );
static bool   CwGen_ProcessStraightKey( float32_t* i_buffer, float32_t* q_buffer, uint32_t size );
static bool   CwGen_ProcessIambic( float32_t* i_buffer, float32_t* q_buffer, uint32_t size );
static void   CwGen_TestFirstPaddle();
static void   CwGen_ResetBufferSending();
static void   CwGen_BreakOver(void);

#ifdef PMR171_BOARD
/* cw-key-memory: TX comes up a little after the press that asks for it (the TX mute 10 ms, the switching, the main loop's
 * look), and longer while a tuner relay settles; what was keyed meanwhile never went out. So from that press on the keyer runs with
 * the hand, in receive too, and each audio block's envelope is written down here; once TX is up the air reads it back, the
 * whole over late by the same number of blocks. TX goes off when the hand's break timer has run out and the last element has
 * been sent, so receive comes back between words as it did. Nothing is kept past the over, or when the key-up is refused,
 * dropped or tripped. */
#define KEEP_N      2048u    /* blocks, 1500 a second, a power of two: 1.36 s; the longest wait for a tuner relay is 1.04 s */
#define KEEP_TONE   0x100u   /* key down, no edge */
#define KEEP_RISE   0x200u   /* the rising edge from this place in sm_table (the low byte) */
#define KEEP_FALL   0x300u   /* the falling edge */
#define KEEP_EDGE   0x300u
#define KEEP_START  0x800u   /* an element's first block */
#define KEEP_LATE   375u     /* 0.25 s: later than a key-up's own time, so a relay was waited for. The next over won't be as late, so
                              * the break is counted from the air's last element: a word's space can't shrink to a key-up's time */
#define KEEP_NET    30u      /* 20 ms past the break time, CwGen_Net */
#ifdef PMR171_CAT
#define KEEP_VOX    Pmr171Vox_Holding()
#else
#define KEEP_VOX    false
#endif
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
#define KEEP_KBD    RadioManagement_KeyboardHolds()   /* usb-kbd: a USB keyboard's TAB, until TAB again */
#else
#define KEEP_KBD    false
#endif
static struct
{
    uint16_t      env[KEEP_N];
    uint32_t      hand;      /* blocks written */
    uint32_t      air;       /* blocks sent: hand - air is how late the air is */
    uint32_t      waiting;   /* elements the hand has begun and the air hasn't */
    uint32_t      begun;     /* the first block of the air's last element */
    bool          sending;   /* and it isn't over */
    volatile bool on;
    bool          up;        /* TX is up for it */
    bool          mute;      /* dropped with an element under way: silent to its end */
    bool          was;       /* the block before had the key down */
    bool          over;      /* the hand's break timer ran out, nothing begun since */
    bool          own;       /* the stop asked for is this one, not the user's, an app's or a protection's */
    bool          dropped;   /* a protection has dropped what was kept, TX not off yet: what is kept now came after it */
    bool          off;       /* the switch to receive runs: nothing reaches the antenna, the hand is kept */
    uint32_t      quiet;     /* blocks since the air's last element */
    uint32_t      idle;      /* CwGen_Net */
    const void   *band;      /* where a key-up that waits was asked for */
    bool          vfo_b;
    soft_dds_t    dds;       /* the air's tone: the other one plays with the hand */
} keep;
static uint16_t keep_env;    /* this block's edge, from the two shapers */
#define KEEPING (keep.on)
#else
#define KEEPING false
#endif

#define CW_SPACE_CHAR		1

// The vertical listing permits easier direct comparison of code vs. character in
// editors by placing both in vertically split window
const uint32_t cw_char_codes[] =
{
		CW_SPACE_CHAR,    // 		-> ' '
		2,    // . 		-> 'E'
		3,    // - 		-> 'T'
		10,   // .. 	-> 'I'
		11,   // .- 	-> 'A'
		14,   // -. 	-> 'N'
		15,   // -- 	-> 'M'
		42,   // ...	-> 'S'
		43,   // ..-	-> 'U'
		46,   // .-.	-> 'R'
		47,   // .--	-> 'W'
		58,	  // -..	-> 'D'
		59,   // -.-	-> 'K'
		62,   // --.	-> 'G'
		63,   // ---	-> 'O'
		170,  // ....	-> 'H'
		171,  // ...-	-> 'V'
		174,  // ..-.	-> 'F'
		186,  // .-..	-> 'L'
		190,  // .--.	-> 'P'
		191,  // .---	-> 'J'
		234,  // -...	-> 'B'
		235,  // -..-	-> 'X'
		238,  // -.-.	-> 'C'
		239,  // -.--	-> 'Y'
		250,  // --..	-> 'Z'
		251,  // --.-	-> 'Q'
		682,  // .....	-> '5'
		683,  // ....-	-> '4'
		687,  // ...--	-> '3'
		703,  // ..---  -> '2'
		767,  // .----  -> '1'
		938,  // -....  -> '6'
		939,  // -...-  -> '='
		942,  // -..-.  -> '/'
		1002, // --...  -> '7'
		1018, // ---..  -> '8'
		1022, // ----.  -> '9'
		1023, // -----  -> '0'
		2810, // ..--.. -> '?'
		2990, // .-..-. -> '_' / '"'
		3003, // .-.-.- -> '.'
		3054, // .--.-. -> '@'
		3070, // .----. -> '\''
		3755, // -....- -> '-'
		4015, // --..-- -> ','
		4074  // ---... -> ':'
};

#define CW_CHAR_CODES (sizeof(cw_char_codes)/sizeof(*cw_char_codes))
const char cw_char_chars[CW_CHAR_CODES] =
{
		' ',
		'E',
		'T',
		'I',
		'A',
		'N',
		'M',
		'S',
		'U',
		'R',
		'W',
		'D',
		'K',
		'G',
		'O',
		'H',
		'V',
		'F',
		'L',
		'P',
		'J',
		'B',
		'X',
		'C',
		'Y',
		'Z',
		'Q',
		'5',
		'4',
		'3',
		'2',
		'1',
		'6',
		'=',
		'/',
		'7',
		'8',
		'9',
		'0',
		'?',
		'"',
		'.',
		'@',
		'\'',
		'-',
		',',
		':'
};

const uint32_t cw_sign_codes[] =
{
		187, //   <AA>
		750, //   <AR>
		746, //   <AS>
		61114, // <CL>
		955, //   <CT>
		43690, // <HH>
		958, //   <KN>
		3775, //  <NJ>
		2747, //  <SK>
		686 //    <SN>
};

#define CW_SIGN_CODES (sizeof(cw_sign_codes)/sizeof(*cw_sign_codes))
const char* cw_sign_chars[CW_SIGN_CODES] =
{
		"AA",
		"AR",
		"AS",
		"CL",
		"CT",
		"HH",
		"KN",
		"NJ",
		"SK",
		"SN"
};

const char cw_sign_onechar[CW_SIGN_CODES] =
{
		'^', // AA
		'+', // AR
		'&', // AS
		'{', // CL
		'}', // CT
		0x7f, // HH
		'(', // KN
		'%', // NJ
		'>', // SK
		'~' // SN
};


// Blackman-Harris function to keep CW signal bandwidth narrow
#define CW_SMOOTH_TBL_SIZE  128
static const float sm_table[CW_SMOOTH_TBL_SIZE] =
{
		0.0,
		0.0000686004957883,
		0.0000945542356652,
		0.0001383179721175,
		0.0002006529396865,
		0.0002826248158738,
		0.0003856036471126,
		0.0005112637206964,
		0.0006615833583608,
		0.0008388446022225,
		0.0010456327590236,
		0.0012848357641460,
		0.0015596433227128,
		0.0018735457812732,
		0.0022303326801620,
		0.0026340909336119,
		0.0030892025821568,
		0.0036003420597745,
		0.0041724729166402,
		0.0048108439372987,
		0.0055209845935232,
		0.0063086997711494,
		0.0071800637107376,
		0.0081414131030473,
		0.0091993392820062,
		0.0103606794601087,
		0.0116325069539978,
		0.0130221203513468,
		0.0145370315740592,
		0.0161849527972270,
		0.0179737821882093,
		0.0199115884355984,
		0.0220065940436903,
		0.0242671573743564,
		0.0267017534248783,
		0.0293189533373318,
		0.0321274026424438,
		0.0351357982484650,
		0.0383528641934459,
		0.0417873261873527,
		0.0454478849786327,
		0.0493431885881256,
		0.0534818034615354,
		0.0578721846000008,
		0.0625226447365667,
		0.0674413226345205,
		0.0726361505915551,
		0.0781148212415210,
		0.0838847537530600,
		0.0899530595316440,
		0.0963265075384118,
		0.1030114893456630,
		0.1100139840548870,
		0.1173395232087210,
		0.1249931558332360,
		0.1329794137513460,
		0.1413022773119520,
		0.1499651416825930,
		0.1589707838558700,
		0.1683213305216760,
		0.1780182269583640,
		0.1880622070962730,
		0.1984532649066170,
		0.2091906272675180,
		0.2202727284569900,
		0.2316971864198910,
		0.2434607809523230,
		0.2555594339426260,
		0.2679881918029900,
		0.2807412102198870,
		0.2938117413448940,
		0.3071921235401840,
		0.3208737737849510,
		0.3348471828403530,
		0.3491019132612700,
		0.3636266003332790,
		0.3784089560027740,
		0.3934357758572420,
		0.4086929492012480,
		0.4241654722618500,
		0.4398374645449960,
		0.4556921883519000,
		0.4717120714516800,
		0.4878787328935640,
		0.5041730119288920,
		0.5205749999999980,
		0.5370640757398780,
		0.5536189429134430,
		0.5702176712181650,
		0.5868377398491150,
		0.6034560837207990,
		0.6200491422259460,
		0.6365929103995070,
		0.6530629923446170,
		0.6694346567663080,
		0.6856828944482830,
		0.7017824774982180,
		0.7177080201778180,
		0.7334340411253520,
		0.7489350267705930,
		0.7641854957350820,
		0.7791600640044710,
		0.7938335106543350,
		0.8081808439064380,
		0.8221773672888840,
		0.8357987456709900,
		0.8490210709420900,
		0.8618209271027980,
		0.8741754545375520,
		0.8860624132385800,
		0.8974602447536510,
		0.9083481326332570,
		0.9187060611570670,
		0.9285148721246550,
		0.9377563195016140,
		0.9464131217191720,
		0.9544690114333140,
		0.9619087825581750,
		0.9687183343980040,
		0.9748847127123550,
		0.9803961475602210,
		0.9852420877805500,
		0.9894132319790110,
		0.9929015559037870,
		0.9957003361066840,
		0.9978041697997700,
		0.9992089908321180,
		0.9999120817258750
};

void CwGen_SetSpeed()
{
	// 1800000 = 1.2s per dit == 1WPM ; 1500 impulse per second audio irq = 1800 ticks per 1 WPM dit
	// we scale with 100 for better precision and easier use of the weight value which is scaled by 100.
	// so 1800 * 100 = 180000

	// weight 1.00
	int32_t dit_time         = 180000/ts.cw_keyer_speed + CW_SMOOTH_STEPS*100;  // +9 =  6ms * 1/1500 =  0,006*1500
	int32_t dah_time         = 3*180000/ts.cw_keyer_speed + CW_SMOOTH_STEPS*100;  // +9 =  6ms * 1/1500 =  0,006*1500
	int32_t pause_time       = 180000/ts.cw_keyer_speed - CW_SMOOTH_STEPS*100;  // -9 = -6ms * 1/1500 = -0,006*1500
	int32_t space_time       = 6*180000/ts.cw_keyer_speed;

	int32_t weight_corr = ((int32_t)ts.cw_keyer_weight-100) * dit_time/100;

	// we add the correction value to both dit and dah and subtract from pause. dah gets less change proportionally because of this
	ps.dit_time = (dit_time + weight_corr)/100;
	ps.dah_time = (dah_time + weight_corr)/100;
	ps.pause_time = (pause_time - weight_corr)/100;
	ps.space_time = space_time / 100;
}

static uint32_t CwGen_GetBreakTime( )
{
    const uint32_t delay = ts.cw_rx_delay*60 + 1; // 40 ms a step at 1500 ticks a second, as the stock
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
    if (is_demod_rtty() || is_demod_psk())
    {
        const uint32_t gap = 18900 / ts.cw_keyer_speed; // fix-368-4: a word gap and a half, 10.5 dits of 1800/WPM ticks: a text keyed by hand is one over
        return delay > gap ? delay : gap;
    }
#endif
    return delay;
}

static void CwGen_SetBreakTime()
{
	ps.break_timer = CwGen_GetBreakTime();      // break timer value
}

/**
 * @brief Initializes CW generator, called once during init phase
 */
void CwGen_Init(void)
{
    // Init Soft DDS
    float freq[2] = { 0.0, 0.0 };
    softdds_configRunIQ(freq,ts.samp_rate,0);

	CwGen_SetSpeed();

    /**
     * FIXME No point doing this check as the function is called during board init,
     * the rest of initialization would fail anyway if called anywhere else
     */
	if (ts.txrx_mode != TRX_MODE_TX  ||  ts.dmod_mode != DEMOD_CW)
	{
		// do not change if currently in CW transmit
		ps.cw_state         = CW_IDLE;
		CwGen_SetBreakTime(); // it ends a first CW key-up nothing was keyed in; RTTY's and PSK's texts it no longer cuts (CwGen_BreakOver)
		ps.key_timer		= 0;
	}

	ps.cw_char = 0;
	ps.space_timer = 0;
	ps.sending_char = 0;
}

/**
 * @brief remove clicks at start of tone
 */
static void CwGen_RemoveClickOnRisingEdge( float32_t* i_buffer, float32_t* q_buffer, uint32_t size )
{
    assert( i_buffer && q_buffer );
    assert( !( size < CW_SMOOTH_LEN )); // size shouldn't be less
#ifdef PMR171_BOARD
    keep_env = KEEP_RISE | ps.sm_tbl_ptr;
#endif
	// Do not overload
	if(ps.sm_tbl_ptr < (CW_SMOOTH_TBL_SIZE ))
	{
		for(int i = 0, j = 0; i < size; i++)
		{
			i_buffer[i] = i_buffer[i] * sm_table[ps.sm_tbl_ptr];
			q_buffer[i] = q_buffer[i] * sm_table[ps.sm_tbl_ptr];

			j++;
			if(j == CW_SMOOTH_LEN)
			{
				j = 0;

				ps.sm_tbl_ptr++;
				if(ps.sm_tbl_ptr > (CW_SMOOTH_TBL_SIZE - 1))
				{
					break;
					// leave loop and return
				}
			}
		}
	}
}

/**
 * @brief remove clicks at end of tone
 */
static void CwGen_RemoveClickOnFallingEdge( float32_t* i_buffer, float32_t* q_buffer, uint32_t size )
{
    assert( i_buffer && q_buffer );
    assert( !( size < CW_SMOOTH_LEN )); // size shouldn't be less
#ifdef PMR171_BOARD
    keep_env = KEEP_FALL | ps.sm_tbl_ptr;
#endif
	// Do not overload
		// Fix ptr, so we start from the last element
    if(ps.sm_tbl_ptr > (CW_SMOOTH_TBL_SIZE - 1))
    {
        ps.sm_tbl_ptr = (CW_SMOOTH_TBL_SIZE - 1);
    }

    for( uint32_t i = 0,j = 0; i < size; i++) // iterate over the I&Q audio buffer elements
    {
        i_buffer[i] = i_buffer[i] * sm_table[ps.sm_tbl_ptr];
        q_buffer[i] = q_buffer[i] * sm_table[ps.sm_tbl_ptr];

        j++;
        if(j == CW_SMOOTH_LEN)
        {
            j = 0;

            if(ps.sm_tbl_ptr > 0) // keep value @ ptr=0 to prevent trailing CW spike
            {
                ps.sm_tbl_ptr--;
            }
        }
    }
}

/* The PTT/dah line as the keyer reads it */
static bool CwGen_DahLine(void)
{
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
	if (over_ends)
	{
		return Pmr171PttPin_Held(PTTPIN_LINE_DAH);
	}
#endif
	return Board_PttDahLinePressed();
}

/**
 * @brief Is the logically DIT pressed (may reverse logic of HW contacts)
 */
static bool CwGen_DitRequested()
{
	bool retval;
	if(ts.cw_paddle_reverse)      // Paddles ARE reversed
	{
		retval =  CwGen_DahLine();
	}
	else        // Paddles NOT reversed
	{
		retval =  Board_DitLinePressed();
	}

	return retval;
}

/**
 * @brief Is the logically DAH pressed (may reverse logic of HW contacts)
 */
static bool CwGen_DahRequested()
{
	bool retval;
	if(!ts.cw_paddle_reverse)      // Paddles NOT reversed
	{
		retval =  CwGen_DahLine();
	}
	else        // Paddles ARE reversed
	{
		retval =  Board_DitLinePressed();
	}

	return retval;
}

uint32_t CwGen_ReverseCode(uint32_t code)
{
	int n[10], c = 0, i = 0;
	uint32_t result = 0;

	while (code > 0)
	{
		n[c++] = code % 4;
		code /= 4;
	}
	for (i=0; i<c; i++)
	{
		result = result * 4 + n[i];
	}

	return result;
}

/*
 * our lookup table has only UperCase letters,
 * so convert every char from the buffer to UPER
 */
static inline uint8_t CwGen_TranslateToUperCase( uint8_t c )
{
    return ( c >= 'a' && c <= 'z' ) ? (c - 32) : c;
}

static bool CwGen_Bug(void) { return ts.cw_keyer_mode == CW_KEYER_MODE_BUG; }

static void CwGen_HandClear(void)
{
    ps.hand[0].n = ps.hand[1].n = ps.hand_rest = 0;
    ps.hand[0].up = ps.hand[1].up = false;
    ps.letter_timer = 0;
}

/* bug, once per audio block: how long the dah paddle has been down. A contact that bounces as it closes is one press */
static void CwGen_HandCount(void)
{
    if (CwGen_Bug() == false && ps.cw_state != CW_HAND)
    {
        CwGen_HandClear();
        return;
    }
    bool down = CwGen_DahRequested();
#ifdef PMR171_BOARD
    if (ts.txrx_mode == TRX_MODE_RX && ts.cw_text_entry == false && KEEPING == false && CatDriver_CatPttActive() == false)
    {
        down = false;   // as CwGen_CheckPaddleState
    }
#endif
    if (ps.hand_rest > 0)
    {
        ps.hand_rest--;
        down = false;
    }
    const uint32_t k = ps.hand[0].up ? 1 : 0;
    if (ps.hand[k].up == false && (down || (ps.hand[k].n > 0 && ps.hand[k].n < CW_SMOOTH_STEPS)))
    {
        ps.hand[k].n++;
    }
    else if (ps.hand[k].up == false && ps.hand[k].n > 0)
    {
        ps.hand[k].up = true;
        ps.hand_rest  = CW_SMOOTH_STEPS;
    }
}

static void CwGen_CheckPaddleState(void)
{
#ifdef PMR171_BOARD
   if (ts.txrx_mode == TRX_MODE_RX && ts.cw_text_entry == false && KEEPING == false && CatDriver_CatPttActive() == false)
   {
      return;   // cw-key-memory: in receive only a press that asked for TX counts, so a refused one can't go out later
   }
#endif
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
   if (CwGen_DahRequested() || CwGen_DitRequested())
   {
      text_fed = false;
   }
#endif
   if (CwGen_DahRequested() && CwGen_Bug() == false)   // bug: CwGen_HandCount
   {
      ps.port_state |= CW_DAH_L;
   }

   if (CwGen_DitRequested())
   {
      ps.port_state |= CW_DIT_L;
   }
}

/* The gap after an element, on each pass: a tap of the other paddle that is over before the gap is counts too, as on the
 * stock. Ultimatic (the stock has none) takes it only from a paddle that was up when the gap began: both let go in the
 * gap send nothing more. On the last pass what is down counts, in every mode. */
static void CwGen_CheckGap(void)
{
    const uint32_t was = ps.port_state;
    CwGen_CheckPaddleState();
    if (ts.cw_keyer_mode == CW_KEYER_MODE_ULTIMATE && ps.key_timer > 1)
    {
        ps.port_state = was | (ps.port_state & ps.gap_take);
    }
}

static void CwGen_CheckDigiBufferState(void)
{
	uint8_t c;

    /** @todo > Refactor, no way to figure out what and why */
    if ( !( ps.sending_char )
         && (! (ps.port_state & CW_END_PROC) && ( ps.space_timer < ( ps.space_time - ps.dah_time ))))
    {
        if ( DigiModes_TxBufferRemove( &c, CW ))
        {
            c = CwGen_TranslateToUperCase( c );
            for (int i = 0; i<CW_CHAR_CODES; i++)
            {
                if (cw_char_chars[i] == c)
                {
                    ps.sending_char = CwGen_ReverseCode(cw_char_codes[i]);
                    /**
                     * If dispatched character is a SPACE just set space timer.
                     * If not, request TxOn
                     */
                    if ( ps.sending_char == 1 )
                    {
                        ps.space_timer = ps.space_time;
                    }
                    else
                    {
                        RadioManagement_Request_TxOn();
                    }
                    break;
                }
            }
        }
    }

    // shift pseudo code further and simulate pressing one of paddles.
    if ( ps.sending_char > 1  )
    {
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
        text_fed = true;
#endif
        uint32_t t = ps.sending_char % 4;
        if ( t == 3 )
        {
            ps.port_state |= CW_DAH_L;
            ps.sending_char /= 4;
        }
        else
        {
            ps.port_state |= CW_DIT_L;
            ps.sending_char /= 4;
        }
    }
}

/**
 * @brief called every 667u (== 1500Hz) from I2S IRQ, does cw tone generation
 * @returns true if a tone is currently being active, false if silence/no tone is requested
 */
bool CwGen_Process( float32_t *i_buffer, float32_t *q_buffer, uint32_t blockSize )
{
	bool text = false;
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
	text_k = Pmr171CwText_Tick();   // once per audio block
	if ((text_k == 2) != text_tone)  // DFCW: the dash a few Hz up, phase continuous; back after
	{
		text_tone = text_k == 2;
		float32_t f[2] = { ts.cw_sidetone_freq + (text_tone ? PMR171_DFCW_SHIFT_HZ : 0.0f), 0.0f };
		softdds_configRunIQ(f, ts.samp_rate, 1);
	}
	if (text_k >= 0)
	{
		text_path = true;
	}
	else if (text_path && ((ps.key_timer == 0 && ps.break_timer == 0) || ts.txrx_mode != TRX_MODE_TX))
	{
		text_path = false;
	}
	text = text_path;
#endif
	return CwGen_Keyer(i_buffer, q_buffer, blockSize, text);
}

/* one audio block of the keyer the settings pick; the straight key's for CAT keying and typed CW */
static bool CwGen_Keyer( float32_t *i_buffer, float32_t *q_buffer, uint32_t blockSize, bool text )
{
	bool retval;
#ifdef PMR171_BOARD
	keep_env = 0;
#endif

	if(( ts.cw_keyer_mode == CW_KEYER_MODE_STRAIGHT ) || CatDriver_CatPttActive() || text)
	{
		// we make sure the remaining code will see the "right" keyer mode
		// since we are running in an interrupt, none will change that outside
		// and we can safely restore after we're done
		uint8_t keyer_mode = ts.cw_keyer_mode;
		ts.cw_keyer_mode = CW_KEYER_MODE_STRAIGHT;
		retval = CwGen_ProcessStraightKey(i_buffer,q_buffer,blockSize);
		ts.cw_keyer_mode = keyer_mode;
	}
	else
	{
		retval = CwGen_ProcessIambic(i_buffer,q_buffer,blockSize);
	}
	return retval;
}

static bool CwGen_ProcessStraightKey( float32_t *i_buffer, float32_t *q_buffer, uint32_t blockSize )
{
	uint32_t retval;

	// simulate paddle interrupt if we do virtual keying via CAT / RS232
	if (( CatDriver_CatPttActive( ) && CatDriver_CWKeyPressed( )) || Board_PttDahLinePressed( ) || CW_TEXT_DOWN)
	{
       if( ps.key_timer == 0 )
       {
          ps.sm_tbl_ptr  = 0;			// smooth table start
          ps.key_timer   = 3;			// rising edge
          CwGen_SetBreakTime();
       }
	}

	// Exit to RX if key_timer is zero and break_timer is zero as well
	if(ps.key_timer == 0)
	{
		if(ps.break_timer > 0)
		{
			if (CW_TEXT_HOLD)
			{
			    CwGen_SetBreakTime();   // typed CW holds TX through its gaps; the break runs after its end
			}
			else if (--ps.break_timer == 0)
			{
			    CwGen_BreakOver();
			}
		}
		retval = false;
	}
	else
	{
		softdds_runIQ(i_buffer,q_buffer,blockSize);
		// ----------------------------------------------------------------
		// Raising slope
		//
		// Smooth start of element
		// key_timer is used to track signal phases for Straight Key mode
		// 	3: rising edge, 2: constant signal, 1: falling edge, 0: signal off
		// key_timer set to 3 (rising edge) in Paddle DAH IRQ
		// on every audio driver sample request shape the form
		// then stop at key_timer = 2 (constant signal)
		if(ps.key_timer > 2)
		{
			CwGen_RemoveClickOnRisingEdge(i_buffer,q_buffer,blockSize);
			if( ps.sm_tbl_ptr >= CW_SMOOTH_TBL_SIZE ) // end of rising edge when pointer at end of table
			{
				ps.key_timer = 2;	// at end of rising edge change to constant signal phase
			}
		}
		// -----------------------------------------------------------------
		// Middle of a symbol - no shaping, just
		// pass soft DDS data (key_timer = 2)
		// ..................
		// -----------------------------------------------------------------
		// Failing edge
		//
		// Do smooth the falling edge
		// key was released, so key_timer goes from 2 to zero
		// then finally switch to RX is performed (here, but on next request)
		if(ps.key_timer < 2)
		{
			CwGen_RemoveClickOnFallingEdge(i_buffer,q_buffer,blockSize);
			if(ps.sm_tbl_ptr == 0) // end of falling edge when pointer at end of table
			{
				CwGen_SetBreakTime();
				ps.key_timer = 0;
			}
		}

		// Key released ?, then shape falling edge until the end of the smooth table is reached
		if
		(
				( ps.key_timer == 2 )
				&&
				(
						( Board_PttDahLinePressed() == false )
						&&
						( CatDriver_CatPttActive() == false || CatDriver_CWKeyPressed() == false )
						&&
						( CW_TEXT_DOWN == false )
				)
		)
		{
			ps.key_timer = 1;	// begin of falling edge
		}
		retval = true;
	}
	return retval;
}

//------------------------------------------------------------------
//
// The Character Identification Function applies dot/dash pattern
// recognition to identify the received character.
//
// The function returns the ASCII code for the character received,
// or 0xff if pattern was not recognized.
//
//------------------------------------------------------------------
uint8_t CwGen_CharacterIdFunc(uint32_t code)
{
	uint8_t out = 0xff; // 0xff selected to indicate ERROR
	// Should never happen - Empty, spike suppression or similar
	if (code == 0)
	{
		out = 0xfe;
	}

	for (int i = 0; i<CW_CHAR_CODES; i++)
	{
		if (cw_char_codes[i] == code)
		{
			out = cw_char_chars[i];
			break;
		}
	}

	if (out == 0xff)
	{
		for (int i = 0; i<CW_SIGN_CODES; i++)
		{
			if (cw_sign_codes[i] == code)
			{
				out = cw_sign_onechar[i];
				break;
			}
		}
	}

	return out;
}

/*
 * Pushed proper char into digi_buffer.
 */
static void CwGen_AddChar( uint32_t code )
{
	char result = '*';
	// need to use a character which is both in morse and rtty

	for ( uint32_t i = 0; i < CW_CHAR_CODES; i++ )
	{
		if ( cw_char_codes[i] == code )
		{
			result = cw_char_chars[i];
            DigiModes_TxBufferPutChar( result, CW );
			break;
		}
	}

	if ( result == '*' )
	{
		for ( uint32_t i = 0; i < CW_SIGN_CODES; i++ )
		{
			if (cw_sign_codes[i] == code)
			{
				result = '-';
                DigiModes_TxBufferPutSign( cw_sign_chars[i], CW );
				break;
			}
		}
		if ( result == '*' )
		{
		    DigiModes_TxBufferPutChar( '*', CW );
		}
	}

	ps.cw_char = 0;
}

static bool CwGen_ProcessIambic( float32_t* i_buffer, float32_t* q_buffer, uint32_t blockSize )
{
	uint32_t retval = false;

	CwGen_HandCount();

	bool rerunStateMachine = false;
	// we use this variable to indicate immediate rerun of the state machine
	// only if we actively generate silence or signal, we do not rerun the machine immediately.

	do {
		rerunStateMachine = false;

		switch(ps.cw_state)
		{
		case CW_IDLE:
		{
			rerunStateMachine = false;

            CwGen_CheckPaddleState();
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
            if (tap)
            {
                ps.port_state |= tap; // pressed in the key-up, maybe up again since
                tap = 0;
                text_fed = false;
            }
#endif
            CwGen_CheckDigiBufferState();
			// at least one paddle is still or has been recently pressed
			if(( ps.port_state & ( CW_DAH_L | CW_DIT_L )) || ps.hand[0].n > 0 )
			{
			    // Note if Dit/Dah is discriminated in this function, it breaks the Iambic-ness!
				ps.cw_state = CW_WAIT;
				rerunStateMachine = true;
			}
			else
			{
				if (ps.letter_timer > 0)
				{
					ps.letter_timer--;
				}
				else if (ps.port_state & CW_END_PROC)
				{
                    if(ps.cw_char > 50000)
                    {
                        CwGen_AddChar(-1);
                    }
                    else
                    {
                        CwGen_AddChar(ps.cw_char);
                    }
					ps.port_state &= ~CW_END_PROC;
					ps.space_timer = ps.space_time;
				}

				if (ps.space_timer > 0)
				{
					if (--ps.space_timer == 0)
					{
						CwGen_AddChar(1);
						if (ps.sending_char == 1)
						{
							ps.sending_char = 0;
						}
					}
				}

				if ( ps.break_timer > 0 /*&& !ps.sending_char*/)
				{
					if (--ps.break_timer == 0)
					{
					    CwGen_BreakOver();
					}
				}

				retval = false;
			}
		}
		break;
		// This is an extra state called after detection of an element to
		// allow the other state machines to settle.
		case CW_WAIT:
		{
			// It is NECESSARY to eliminate a "glitch" at the beginning of the
		    // first Iambic Morse DIT element in a string!
		    if ( ts.txrx_mode == TRX_MODE_TX || ts.cw_text_entry || KEEPING )
		    {
                ps.cw_state = CW_DIT_CHECK;
                rerunStateMachine = true;
		    }
		}
		break;
		case CW_DIT_CHECK:
		{
			if (ps.port_state & CW_DIT_L)
			{
				ps.port_state |= CW_DIT_PROC;
				ps.key_timer   = ps.dit_time;
				ps.cw_state    = CW_KEY_DOWN;
				ps.cw_char     = ps.cw_char * 4 + 2;
			}
			else
			{
				ps.cw_state = CW_DAH_CHECK;
			}
			rerunStateMachine = true;
		}
		break;
		case CW_DAH_CHECK:
		{
			if (ps.hand[0].n > 0)
			{
				ps.port_state &= ~( CW_DIT_L + CW_DAH_L );
				ps.hand_sent  = 0;
				ps.sm_tbl_ptr = 0;
				ps.key_timer  = 1;	// not at rest
				ps.cw_state   = CW_HAND;
			}
			else if (ps.port_state & CW_DAH_L)
			{
				ps.key_timer = ps.dah_time;
				ps.cw_char   = ps.cw_char * 4 + 3;
				ps.cw_state  = CW_KEY_DOWN;
			}
			else
			{
				CwGen_SetBreakTime();
                ps.port_state |= CW_END_PROC;
				ps.cw_state    = CW_IDLE;
			}
			rerunStateMachine = true;
		}
		break;
		case CW_HAND:
		{
			softdds_runIQ( i_buffer, q_buffer, blockSize );
			ps.hand_sent++;
			retval = true;
			if (ps.hand[0].n == 0)
			{
				ps.hand[0].up = true;	// a stop took this dash's count (CwGen_HandClear): it closes now, nothing else would end it
			}
			if (ps.hand[0].up)
			{
				CwGen_CheckPaddleState();	// the hand is past this dash: a dit's tap counts
			}
			if (ps.hand_sent < CW_SMOOTH_STEPS)
			{
				CwGen_RemoveClickOnRisingEdge( i_buffer, q_buffer, blockSize );
			}
			else if (ps.hand[0].up && ps.hand_sent > ps.hand[0].n)
			{
				CwGen_RemoveClickOnFallingEdge( i_buffer, q_buffer, blockSize );
				if (ps.sm_tbl_ptr == 0)
				{
					ps.cw_char   = ps.cw_char * 4 + (ps.hand[0].n < (uint32_t)(2 * ps.dit_time) ? 2 : 3);
					ps.hand[0]   = ps.hand[1];
					ps.hand[1].n = 0;
					ps.hand[1].up = false;
					ps.key_timer = ps.pause_time;
					ps.cw_state  = CW_PAUSE;
				}
			}
		}
		break;
		case CW_KEY_DOWN:
		{
			softdds_runIQ( i_buffer, q_buffer, blockSize );
			ps.key_timer--;

			// Smooth start of element - initial
			ps.sm_tbl_ptr = 0;
			CwGen_RemoveClickOnRisingEdge( i_buffer, q_buffer, blockSize );

			ps.port_state &= ~( CW_DIT_L + CW_DAH_L );
			ps.cw_state    = CW_KEY_UP;
			retval = true;
		}
		break;
		case CW_KEY_UP:
		{
			if(ps.key_timer == 0)
			{
				ps.key_timer = ps.pause_time;
				ps.cw_state  = CW_PAUSE;
				ps.gap_take  = ps.cw_char % 4 == 2 ? (CwGen_DahRequested() ? 0 : CW_DAH_L) : (CwGen_DitRequested() ? 0 : CW_DIT_L);
			}
			else
			{
				softdds_runIQ(i_buffer,q_buffer,blockSize);
				ps.key_timer--;

				// Smooth start of element - continue
				if(ps.key_timer > (ps.dit_time/2))
				{
					CwGen_RemoveClickOnRisingEdge(i_buffer,q_buffer,blockSize);
				}
				// Smooth end of element
				if(ps.key_timer < CW_SMOOTH_STEPS)
				{
					CwGen_RemoveClickOnFallingEdge(i_buffer,q_buffer,blockSize);
				}

				if(ts.cw_keyer_mode == CW_KEYER_MODE_IAM_B)
				{
                    CwGen_CheckPaddleState();
				}
				retval = true;
			}
		}
		break;
		case CW_PAUSE:
		{
			CwGen_CheckGap();
			ps.key_timer--;
			if(ps.key_timer == 0)
			{
				if (ts.cw_keyer_mode == CW_KEYER_MODE_IAM_A || ts.cw_keyer_mode == CW_KEYER_MODE_IAM_B)
				{
					if (ps.port_state & CW_DIT_PROC)
					{
						ps.port_state &= ~(CW_DIT_L + CW_DIT_PROC);
						ps.cw_state    = CW_DAH_CHECK;
					}
					else
					{
                        ps.port_state |= CW_END_PROC;

						ps.port_state &= ~(CW_DAH_L);
						CwGen_SetBreakTime();
						ps.cw_state    = CW_IDLE;
					}
				}
				else if (CwGen_Bug())
				{
					ps.port_state &= ~CW_DIT_PROC;
					if (ps.hand[0].n > 0 || (ps.port_state & CW_DAH_L))	// the dah paddle ends a run of dits
					{
						ps.cw_state = CW_DAH_CHECK;
					}
					else if (ps.port_state & CW_DIT_L)
					{
						ps.cw_state = CW_DIT_CHECK;
					}
					else
					{
						ps.port_state |= CW_END_PROC;
						ps.letter_timer = CW_TEXT_FED ? 0 : ps.dit_time;
						CwGen_SetBreakTime();
						ps.cw_state = CW_IDLE;
					}
				}
				else // CW_KEYER_MODE_ULTIMATE
				{
					CwGen_TestFirstPaddle();
                    if((ps.port_state & CW_DAH_L) && (ps.ultim == 0 || !CwGen_DahRequested())) // up again: a tap in the gap
                    {
                        ps.port_state &= ~(CW_DIT_L + CW_DIT_PROC);
                        ps.cw_state   = CW_DAH_CHECK;
                    }
                    else
                    {
                        ps.port_state |= CW_END_PROC;
                        ps.port_state &= ~(CW_DAH_L);
                        CwGen_SetBreakTime();
                        ps.cw_state    = CW_IDLE;
                    }
				}
				rerunStateMachine = true;
			}
		}
		break;
		default:
			break;
		}
	} while (rerunStateMachine);

	return retval;
}


/* The break time has run out. In RTTY and PSK the PTT handler sees that by itself, with all else that holds TX */
/* In CW: TX off, or once the air gets here */
static void CwGen_BreakOver(void)
{
#if defined(PMR171_BOARD) && !defined(PMR171_RX_ONLY)
    if (is_demod_rtty() || is_demod_psk() || KEEP_KBD) // usb-kbd: a USB keyboard's CW over lasts until TAB
    {
        return;
    }
#endif
#ifdef PMR171_BOARD
	if (keep.on)
	{
		keep.over = true;   // CwGen_ProcessTx asks
		return;
	}
#endif
	RadioManagement_Request_TxOff();
}

static void CwGen_TestFirstPaddle()
{
	if(ts.cw_keyer_mode == CW_KEYER_MODE_ULTIMATE)
	{
		if(!CwGen_DitRequested() && CwGen_DahRequested())
		{
			ps.ultim = 1;
		}

		if(CwGen_DitRequested() && !CwGen_DahRequested())
		{
			ps.ultim = 0;
		}
	}
}

#ifdef PMR171_BOARD
static inline uint16_t CwGen_Kept(uint32_t block) { return keep.env[block % KEEP_N]; }

/* the block the keyer just made, written down for the air */
static void CwGen_KeepBlock(bool down)
{
    const bool start = down && (keep.was == false || keep_env == KEEP_RISE);
    uint16_t e = down ? (keep_env ? keep_env : KEEP_TONE) : 0;
    keep.was = down;
    keep.mute = keep.mute && down && start == false;
    if (keep.mute)
    {
        e = 0;
    }
    else if (start)
    {
        e |= KEEP_START;
        keep.waiting++;
        keep.over = false;
    }
    keep.env[keep.hand++ % KEEP_N] = e;
}

/* the over is done, or its TX never came: the keyer at rest, nothing left for a later one */
static void CwGen_KeepEnd(void)
{
    keep.on = keep.up = keep.mute = keep.was = keep.over = keep.own = keep.dropped = keep.sending = false;
    keep.waiting = 0;
    keep.band = NULL;
    keep.air = keep.hand;
    if (ps.key_timer != 0 || ps.cw_state != CW_IDLE)
    {
        ps.key_timer = 0;
        ps.cw_state  = CW_IDLE;
        ps.cw_char   = 0;
    }
    ps.port_state &= ~(CW_DIT_L | CW_DAH_L | CW_DIT_PROC);
    ps.break_timer = 0;
    CwGen_HandClear();
}

/* From a key line's interrupt, its TX request made: keep what is keyed from here on. A key-up CAT holds keeps nothing: its
 * keying goes out as it comes. */
void CwGen_KeyAsked(void)
{
    if (keep.on || ts.dmod_mode != DEMOD_CW || ts.cw_text_entry || ts.ptt_req == false
            || (ts.txrx_mode == TRX_MODE_RX && CatDriver_CatPttActive()))
    {
        return;
    }
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    keep.up = ts.txrx_mode == TRX_MODE_TX && keep.off == false;   /* up already: on the air with the hand; kept should it end under this press */
    if (keep.up == false)
    {
        CwGen_KeepEnd();
    }
    keep.on = true;
    __set_PRIMASK(primask);
}

/* The switch to receive begins (SwitchTxRx). What is pressed from here on goes out whole at the next key-up. */
void CwGen_TxEnds(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (keep.up && keep.own == false && keep.dropped == false)
    {
        CwGen_DropKept();   // someone else's stop, a refusal: nothing keyed before it is sent
        ps.port_state &= ~(CW_DIT_L | CW_DAH_L);   // nor a tap this gap has taken: a press while TX goes off would send it first
        CwGen_HandClear();
    }
    else if (keep.sending)  // pressed as TX went off: the element that cuts comes again, whole
    {
        if (keep.hand - keep.begun < KEEP_N)
        {
            keep.air = keep.begun;
            keep.waiting++;
        }
        else
        {
            keep.mute = true;
        }
    }
    keep.up = keep.own = keep.dropped = keep.sending = false;
    keep.band = NULL;
    keep.off = true;
    __set_PRIMASK(primask);
}

/* Each audio block with no CW going out: receive, both switches, TX's first muted blocks. True: the hand's keyer ran here. */
bool CwGen_Keep( float32_t *i_buffer, float32_t *q_buffer, uint32_t blockSize )
{
    if (ts.txrx_mode == TRX_MODE_RX)
    {
        if (keep.on && (ts.ptt_req == false || ts.dmod_mode != DEMOD_CW || ts.cw_text_entry))
        {
            CwGen_KeepEnd();   // refused, let go, or the over is done
        }
        keep.up = keep.off = false;
    }
    if (keep.on == false || keep.up)
    {
        return false;
    }
#ifndef PMR171_RX_ONLY
    text_k = Pmr171CwText_Tick();   // -1: the press ended any send
#endif
    CwGen_KeepBlock(CwGen_Keyer(i_buffer, q_buffer, blockSize, false));
    if (keep.waiting == 0)
    {
        keep.air = keep.hand;
    }
    else
    {
        while ((CwGen_Kept(keep.air) & KEEP_START) == 0)
        {
            keep.air++;   // to the first element not sent
        }
        if (keep.hand - keep.air >= KEEP_N)
        {
            CwGen_KeepEnd();                 // full: no TX in all that time, so the request goes too, and the screen says so
            RadioManagement_Request_TxOff();
            Pmr171TxRefuse_Note(TXR_BUSY);
        }
    }
    return true;
}

/* The last net: CW TX with nothing on the air, no key down, nothing waiting and nobody holding it ends by itself, whatever
 * brought it up, the break time after the last of them. */
static void CwGen_Net(bool on)
{
    if (on || keep.waiting != 0 || ts.tx_stop_req || ps.key_timer != 0 || ps.cw_state != CW_IDLE || ps.break_timer != 0
            || ps.sending_char != 0 || CW_TEXT_HOLD || CatDriver_CatPttActive() || KEEP_VOX || KEEP_KBD || Board_PttDahLinePressed()
            || (ts.cw_keyer_mode != CW_KEYER_MODE_STRAIGHT && Board_DitLinePressed()))
    {
        keep.idle = 0;
    }
    else if (++keep.idle > CwGen_GetBreakTime() + KEEP_NET)
    {
        keep.idle = 0;
        keep.own = true;
        RadioManagement_Request_TxOff();
    }
}

/* One audio block of CW TX: the tone with the hand in side, the air's in the I and Q buffers. True: a tone on the air. */
bool CwGen_ProcessTx( float32_t *i_buffer, float32_t *q_buffer, float32_t *side, uint32_t blockSize )
{
    if (keep.off)   // the switch to receive, its mute over: the carrier is gone
    {
        (void)CwGen_Keep(i_buffer, q_buffer, blockSize);
        for (uint32_t i = 0; i < blockSize; i++)
        {
            side[i] = 0;
        }
        return false;
    }
    if (ts.tx_stop_req == false)
    {
        keep.own = false;   // a press cancelled it
    }
    const bool down = CwGen_Process(i_buffer, q_buffer, blockSize);
    for (uint32_t i = 0; i < blockSize; i++)
    {
        side[i] = down ? i_buffer[i] : 0;
    }
    if (keep.on == false)
    {
        CwGen_Net(down);
        return down;
    }
    CwGen_KeepBlock(down);
    keep.up = true;
    const uint16_t e = CwGen_Kept(keep.air++);
    if (e & KEEP_START)
    {
        keep.waiting--;
        keep.begun = keep.air - 1u;
    }
    keep.sending = (e & KEEP_EDGE) != 0;
    keep.quiet = keep.sending ? 0 : keep.quiet + 1u;
    CwGen_Net(keep.sending);
    if ((e & KEEP_EDGE) == 0)
    {
        if (keep.over && keep.waiting == 0 && ts.tx_stop_req == false && CW_TEXT_HOLD == false && CatDriver_CatPttActive() == false && KEEP_KBD == false
                && (keep.hand - keep.air < KEEP_LATE || keep.quiet > CwGen_GetBreakTime()))
        {
            keep.own = true;
            RadioManagement_Request_TxOff();
        }
        return false;
    }
    if (keep.air != keep.hand)   // late: a tone of its own, shaped as that block was
    {
        if (e & KEEP_START)
        {
            softdds_setFreqDDS(&keep.dds, ts.cw_sidetone_freq, ts.samp_rate, true);
        }
        softdds_genIQSingleTone(&keep.dds, i_buffer, q_buffer, blockSize);
        const uint32_t at = ps.sm_tbl_ptr;
        ps.sm_tbl_ptr = e & 0xFFu;
        if ((e & KEEP_EDGE) == KEEP_RISE)
        {
            CwGen_RemoveClickOnRisingEdge(i_buffer, q_buffer, blockSize);
        }
        else if ((e & KEEP_EDGE) == KEEP_FALL)
        {
            CwGen_RemoveClickOnFallingEdge(i_buffer, q_buffer, blockSize);
        }
        ps.sm_tbl_ptr = at;
    }
    return true;
}

/* An element waits for TX: the request holds though the key is up again (the tuner's relays, a scan's stop). */
bool CwGen_KeysKept(void)
{
    return keep.on && keep.up == false && keep.waiting != 0;
}

/* Each look at a key-up that the tuner may hold: true once the band or the VFO is another than at the first one, so what was
 * keyed was for the old one. */
bool CwGen_KeptMoved(void)
{
    if (CwGen_KeysKept() == false)
    {
        return false;
    }
    const void *const band = keep.band;   // the audio interrupt may clear it
    if (band == NULL)
    {
        keep.vfo_b = is_vfo_b();
        keep.band = ts.band;
        return false;
    }
    return band != ts.band || keep.vfo_b != is_vfo_b();
}

/* A trip or a refusal: nothing keyed so far is sent, now or later; an element under way stays silent to its end. */
void CwGen_DropKept(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    keep.waiting = 0;
    keep.air = keep.hand;
    keep.sending = false;
    keep.mute = keep.on && keep.was;
    keep.dropped = keep.up;
    __set_PRIMASK(primask);
}
#ifndef PMR171_RX_ONLY
/* fix-368-2: a stopped text's TX goes off inside an element or its break time, and the keyer runs in TX only: the rest
 * would be keyed at the start of the next over, or end it. With interrupts off. The hand's own element stays. */
static void CwGen_TextGone(void)
{
    if (text_path || text_fed)
    {
        ps.key_timer   = 0;
        ps.break_timer = 0;
        ps.sm_tbl_ptr  = 0;
        ps.cw_state    = CW_IDLE;
        ps.cw_char     = 0;
        ps.port_state &= ~(CW_DIT_L | CW_DAH_L | CW_DIT_PROC | CW_END_PROC);
        CwGen_HandClear();
    }
    text_path = text_fed = false;
}

/* The switch to receive (SwitchTxRx), the output already muted, and PSK's closing tone (HandlePttOnOff).
 * fix-368-3: in RTTY and PSK the keyer types: what it, or a text cut short, left in the queue goes too, and an element half typed, or the next over starts with them. A straight
 * key's CW never reads the queue. While the UI has the queue it is the macro recorder's */
void CwGen_TxOff(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const uint32_t reader = DigiModes_TxBufferGetCurrentConsumer();
    const bool typed = reader == RTTY || reader == BPSK;
    if (typed && keep_next)
    {
        __set_PRIMASK(primask);
        return;
    }
    tap = 0;
    if (typed)
    {
        text_fed = true;
        ps.space_timer = 0;
    }
    CwGen_TextGone();
    if (typed || (reader == CW && ts.cw_keyer_mode == CW_KEYER_MODE_STRAIGHT))
    {
        DigiModes_TxBufferReset();
        ps.sending_char = 0;
    }
    __set_PRIMASK(primask);
}

/* fix-368-4: RTTY and PSK. A paddle's edge, from its interrupt; never the mic's PTT. In TX the keyer reads the line itself */
void CwGen_PaddleTap(bool dah_line)
{
    if ((is_demod_rtty() || is_demod_psk()) && ts.cw_keyer_mode != CW_KEYER_MODE_STRAIGHT)
    {
        tapped = true;
        if (ts.txrx_mode != TRX_MODE_TX)
        {
            tap |= dah_line != (ts.cw_paddle_reverse != 0) ? CW_DAH_L : CW_DIT_L;
        }
    }
}

/* From the PTT handler, with interrupts off: how far the end of an RTTY or PSK over is */
void CwGen_Over(cwgen_over_t at)
{
    keep_next = at == CWGEN_OVER_SWITCH;
    over_ends = at == CWGEN_OVER_ENDS || at == CWGEN_OVER_SWITCH;
    if (at == CWGEN_OVER_ENDS || at == CWGEN_OVER_NONE)
    {
        tapped = false;
    }
    if (at == CWGEN_OVER_NONE)
    {
        tap = 0; // in receive with no TX asked for: that key-up was refused or let go
    }
}

bool CwGen_OverEnds(void)
{
    return over_ends;
}

/* Something keyed or queued isn't sent yet, a paddle is down, or the break time after the last element runs */
bool CwGen_TypedBusy(void)
{
    if (DigiModes_TxBufferHasDataFor(RTTY) || DigiModes_TxBufferHasDataFor(BPSK))
    {
        return true;
    }
    return ts.cw_keyer_mode != CW_KEYER_MODE_STRAIGHT // it doesn't run with a straight key: what it holds stands still
            && (Board_DitLinePressed() || tap != 0 || ps.cw_state != CW_IDLE || ps.break_timer > 0 || ps.hand[0].n > 0 || (ps.port_state & (CW_DIT_L | CW_DAH_L | CW_END_PROC)) != 0);
}

/* The next over has something to send: keyed by hand since this one's end, or put there with a TX request */
bool CwGen_TypedNext(bool asked)
{
    return (asked || tapped) && CwGen_TypedBusy();
}
#endif

// PMR-171 TX protection: at a trip, nothing queued may key again (pmr171_txprotect_glue.c).
// From the main loop; the sender runs in the audio interrupt, so with interrupts off.
void CwGen_AbortSending(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    DigiModes_TxBufferReset();
    ps.sending_char = 0;
    ps.port_state &= ~(CW_DIT_L | CW_DAH_L);   // what a key's over has kept stays: the refusal may be another asker's
    if (ps.cw_state != CW_HAND)
    {
        CwGen_HandClear();
    }
#ifndef PMR171_RX_ONLY
    tap = 0;
    tapped = false;
    if (ts.txrx_mode != TRX_MODE_TX)
    {
        CwGen_TextGone();   // TX went off under the text
    }
#endif
    __set_PRIMASK(primask);
}

/* page-roll (review-366 M1): the keyer as after a break: no element latched or under way, no break running. From
 * RadioManagement_TxStale, in receive, with interrupts off. */
void CwGen_DropKeys(void)
{
    CwGen_AbortSending();
    CwGen_KeepEnd();                       /* what a press before the erase kept: a press before the next audio block would send it */
    ps.port_state  = 0;
    ps.cw_state    = CW_IDLE;
    ps.key_timer   = 0;
    ps.break_timer = 0;
    ps.cw_char     = 0;
}

bool CwGen_SenderBusy(void)
{
    return ps.sending_char != 0 || DigiModes_TxBufferHasDataFor(CW) != 0;
}
#endif

void CwGen_ResetBufferSending()
{
	if (!ts.cw_text_entry && ts.dmod_mode == DEMOD_CW)
	{
		DigiModes_TxBufferReset();
		ps.sending_char = 0;
	}
}

/**
 * @brief request switch to TX and sets timers, only does something if not in straight key mode
 */
void CwGen_DitIRQ(void)
{
    CwGen_ResetBufferSending();

    // CW mode handler - no dit interrupt in straight key mode
    if(ts.cw_keyer_mode != CW_KEYER_MODE_STRAIGHT)
    {
        CwGen_TestFirstPaddle();
    }
}

/**
 * @brief request switch to TX and sets timers
 */
void CwGen_DahIRQ(void)
{
    CwGen_DitIRQ();
}
