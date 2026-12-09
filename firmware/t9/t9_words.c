/* SPDX-License-Identifier: GPL-3.0-or-later
 * t9's radio words and phrases, written for this project. Words are upper case, one space
 * apart, in rank order: for the same keys the earlier word is offered first. The English
 * words (wordfreq's, CC BY-SA 4.0) are in t9_english.c, which tools/t9/gen_table.py builds
 * from tools/t9/english.txt and this list: rerun it after a change here (make test checks).
 * CW, FT8 and RTTY offer these words first, then the English ones; JS8, APRS and free text
 * merge the two (gen_table.py says how). Every character must be on keys 1-9 (0 is space),
 * so a word with the digit 0 can't be typed predictively and stays out. Prosigns are <AR>
 * and the rest: key 1, the letters, key 1. test_t9 checks there are no repeats and that
 * every word can be typed. */
#include "t9.h"

T9_BANK2 const char t9_words[] =
    /* radio words, in rank order */
    "CQ DE TNX 73 FB OM RST QTH WX ANT PWR HR UR ES GM GN GA GE TU 88 K R KN BK PSE "
    "QSO QSL QRZ QRM QRN QSB QSY QRP QRO QRT QRL QRS QRQ QRV QRX QSK QSP QST QTC QTR QRG "
    "QRA QRU QRK QSA QSD QRH QRI QSG QSM QSZ QTX "
    "AGN ABT BCNU BTU CFM CL CPY CUL CUAGN DX DR ENUF FER GL GUD HPE HW HV INFO LID MNI NR NW "
    "OB OP OT PSED RPT RIG RX TX SIG SKED SRI TKS VY WID WKD WKG WL XYL YL XCVR XMTR RCVR "
    "5NN 599 59 579 589 559 449 TFC BURO DIR EL NIL UFB WRK YRS RR GB GD CONDX "
    "THE AND YOU FOR ARE CW SSB USB LSB AM FM NFM WFM DMR D-STAR C4FM FT8 FT4 JS8 RTTY PSK31 PSK APRS SSTV WSPR "
    "JT65 JT9 MSK144 Q65 OLIVIA HELL QRSS PKT PACKET AX25 VARA ARDOP WINLINK M17 FREEDV "
    "HF VHF UHF MF LF 6M 2M 17M 15M 12M SWR AGC ALC RIT XIT VFO MEM BW NB DSP ATU SPLIT DUAL "
    "BEAM DIPOLE VERT YAGI LOOP WIRE EFHW NVIS KW ELEV MTRS FT "
    "<AR> <SK> <KN> <BT> <BK> <AS> <HH> <KA> <VE> <SOS> "
    "POTA SOTA IOTA WWFF DXCC GRID LOCATOR CONTEST NET HAM HAMS "
    /* key 1 alone */
    ". ? , / - = + ' ! : @ "
    /* radio words that aren't among the commonest English ones */
    "AFFIRMATIVE COAX FREQ KEYER LOGGED MAST MAYDAY PADDLE PROPAGATION TEMP TUNER CLOUDY "
    /* every letter and digit alone, so a key always gives something */
    "A B C D E F G H I J L M N O P Q S T U V W X Y Z 1 2 3 4 5 6 7 8 9";
const size_t t9_words_size = sizeof t9_words - 1;

/* Phrase keys: the name typed predictively, then T9_KPHRASE. {UTC} and {NR} are left for
 * cwt_expand at send time, on CW only. */
const t9_phrase_t t9_phrases[] = {
    { "CQ",   "CQ CQ CQ DE {CALL} {CALL} K" },
    { "QRZ",  "QRZ DE {CALL} K" },
    { "RST",  "UR RST {RST} {RST}" },
    { "NAME", "NAME HR {NAME} {NAME}" },
    { "QTH",  "QTH {GRID} {GRID}" },
    { "TNX",  "TNX FER QSO 73 DE {CALL} <SK>" },
    { "73",   "73 ES GL DE {CALL} <SK>" },
    { "TEST", "TEST {CALL} {CALL}" },
    { "NR",   "{RST} {NR}" },
};
const unsigned t9_phrase_count = sizeof t9_phrases / sizeof t9_phrases[0];
