# nbems-forms: emergency message forms in the web app

Branch `nbems-forms` (main repository only; the fork is unchanged). Written by the job, 3 Dec 2026.

- **Format source:** W1HKJ's help pages, w1hkj.org/flmsg-help (index, transfer, ICS-213, radiogram and plain text pages) and w1hkj.org/flwrap-help: they describe the wrap (identifier blocks with "a 16 bit checksum", text kept as is, not for CW or RTTY) but not its bytes or the checksum's algorithm. The envelope `[WRAP:beg][WRAP:lf][WRAP:fn NAME]...[WRAP:chksum XXXX][WRAP:end]`, the CRC-16 (poly 0xA001 reflected, start 0xFFFF, no XOR out: CRC-16/MODBUS, four upper-case hex digits, over `[WRAP:beg]` up to `[WRAP:chksum`) and the `:tag:LENGTH value` field layout are from knowledge of the format, not a published page: confidence medium. Code written fresh, no fldigi, flwrap or flmsg source read or copied.
- **Forms:** ICS-213, radiogram (ARRL NTS, the check counted from the text when left blank) and plain text, as briefed. Field tags are flmsg's as best known.
- **Next:** see the end.
