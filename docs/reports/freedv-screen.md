# freedv-screen report (in progress)

Branch `freedv-screen` in both repositories.

1. Host side (firmware/uikeys, firmware/uimodes): FreeDV in the Modes list after FM (`UK_MD_FDV`, mask bit 5, `UK_MODES` 10, all-on 0x3FF), its panel `UK_P_M_FDV` (Submode 1600/700D, Squelch, Squelch level -2 to 10 dB, Text sent, Clip), FreeDV home `UM_H_FDV`, ▲▼ scrolls the heard list, the heard list and text-channel message parser `um_fdv_*`. test_uikeys 9110 checks, test_uimodes 133 checks, 0 failed.

Next: the fork's glue (mode key, the FreeDV screen, the panel's UHSDR side), panelsim scenes, builds.
