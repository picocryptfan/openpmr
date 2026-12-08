# app-aprs: the APRS tile (app series 6), receive only

- Running record. Main fb71b166 (firmware/aprsapp: station table, messages, distance and bearing, texts, frames filed; test_aprsapp 72 checks); uiapps view and keys (test_uiapps 22,807 checks, 0 failed).
- Next: fork glue (store in pmr171_aprs_glue.c, fed from pmr171_dec_glue.c's packet records, drawn in pmr171_uiapps_glue.c), panelsim scenes aprsnone, aprs, aprsdetail, aprsmsgs, then the check chain.
