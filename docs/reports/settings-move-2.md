# settings-move-2

Base settings-move acc6f842 / fork 28a54112. Fork commits are on `settings-move-2` in `uhsdr/`.

- Item 1 (review finding 1), main c42f2708: panelsim's "set" scene now writes the 18 moved Display and Sound rows (lo, then hi) through `Pmr171UiApps_RowSetLink`, reads each back, and counts the stubs' side effects; the volume clamp is checked on its own. Throwaway breaks of the glue, each reverted, each failed the scene (rc 2): `Codec_VolumeLineOut` removed (row 16), the EQ's `AudioDriver_SetProcessingChain` removed (row 17), `KeyBeepPrepare` removed (row 13), the clamp removed (row 14). The TX EQ case moves to the table in group 3, so its band offset is tested on the table rows there.

Next: group 3 Transmit.
