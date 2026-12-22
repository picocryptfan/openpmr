# chan-txoff-2: cut RadioManagement_ChangeFrequency's keyed move out of radio_management.c, from the TX
# policy's check through the relay rule to the closing brace after the move's factor (recall-follow-2), with a #line (f, set by the caller).
/const txp_result_t txp = Pmr171TxPolicy_Check\(dial_freq, ts.dmod_mode\);/ { on = 1; printf "#line %d \"%s\"\n", NR, f }
on && done { print; exit }
on { print }
on && /Pmr171EepromCal_MoveFactor\(/ { done = 1 }   # recall-follow-2: on through the relay rule and the move's factor
