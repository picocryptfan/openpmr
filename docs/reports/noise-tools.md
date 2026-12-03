# noise-tools report (roadmap 14)

Branches `noise-tools` here and in the fork. Written 03 Dec 2026 01:47 UTC.

1. NB (fork 73f07889): UHSDR's live blanker is the LPC one (`alt_noise_blanking`), now `drivers/pmr171/pmr171_nb.c` with a pulse count (`pmr171_nb_pulses`) and a time constant (`pmr171_nb_tc_ms`, 0 = per frame as UHSDR, the default). Test `test_nb` (12 kHz, 3 s, setting 10, 12 rows checked, 24 checks): over a tone, ignition 300 pulses, 262 found, error 7.2 -> -1.7 dB; power line 90, 82 found, -4.3 -> -14.3 dB; fence 3, 4 found, -8.1 -> -34.9 dB; clean tone 1 false pulse, unchanged. Over speech-shaped noise: ignition 262/300, 7.9 -> -0.7 dB; power line 81/90, -3.6 -> -12.6 dB; fence 3/3, -7.4 -> -44.3 dB; clean 0 false. A 200 ms time constant adds false pulses (83 on clean speech, 13 to 41 around a fence tick): it stays at 0.

## Next
- The NB runs only on 12 kHz NR frames (`AudioDriver_RxProcessorNoiseReduction` when `sampleRateDecim == 12000`): with wider filters it doesn't run at all, a likely cause of "seems to do nothing". Guess, not traced: the missed 1 in 8 ignition pulses fall in the last 13 samples of each 128-sample frame, which the search never covers.
