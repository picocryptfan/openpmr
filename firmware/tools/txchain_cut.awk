# cat-modes: cut the PMR-171's key-up refusal chain out of radio_management.c's
# RadioManagement_SwitchTxRx, from UHSDR's frequency check to the line before is_demod_psk(),
# with a #line so a compile error points at the fork's file (f, set by the caller).
/tx_ok = RadioManagement_ValidateFrequencyForTX\(tune_new\) != OSC_TUNE_IMPOSSIBLE;/ { on = 1; printf "#line %d \"%s\"\n", NR, f }
/if \(is_demod_psk\(\)\)/ { on = 0 }
on
