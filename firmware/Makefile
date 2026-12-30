# SPDX-License-Identifier: GPL-3.0-or-later
# PMR-171 open firmware — reconstruction modules.
#
#   make test     build + run the host self-tests
#   make check    -Wall -Wextra -Werror compile of the portable cores
#
# The CAT, channel_manager, txpolicy, calib, softi2c, expander, rfpath (with rfp_tune), si5351, spipll, eepromcal, codec, txprotect and oproto cores are portable C11 with no hardware deps, so
# they build with the host compiler for testing and CI.

CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Werror -Icat -Iworldchan -Ichannel -Itxpolicy -Icalib -Isofti2c -Iexpander -Irfpath -Isi5351 -Ikeys -Ispipll -Ieepromcal -Ibk4819 -Iusbid -Imeters -Icodec -Itxprotect -Ipwrtab -Iwattset -Iwattstab -Itxrefuse -Ioproto -Irtsrule -Icwprac -Iopctl -Irxpanel -Ipacket -Iscan -Imemmap -Icwtext -Iacall -It9 -Ichanstore -Iarena -Iwspr -Ift8 -I$(FTL_DIR) -Ichanui -Ichansets -Ibtmod -Ifmchip -Ifmapp -Imusicapp -Ikeyerapp -Ikeyer -Ilights -Ipower -Ivox -Ibandpull -Ifsk -Inavtex -Idsc -Ihell -Idecrx -Isstv -Iwefax -Igps -Imainview -Iuikeys -Isbflip -Iuiapps -Isettings -Ifwupdate -Iuimodes -Ispidma -Iscrhold -Iswrsweep -Iuitime -Icpuload -Ifiltsel -Iinclude -Ipttpin -Itxswitch -Icompass -Idmr
CORE     = cat/cat_proto.c cat/cat_dispatch.c cat/cat_status.c channel/channel_manager.c cat/cat_ports.c
TXP      = txpolicy/txpolicy.c txpolicy/txpolicy_plans.c
CAL      = calib/calib.c
EXP      = softi2c/softi2c.c expander/expander.c
RFP      = rfpath/rfpath.c
SIP      = si5351/si5351_plan.c
KEY      = keys/keys.c keys/keys_map.c
SPL      = spipll/spipll.c
RXP      = rxpanel/rxpanel.c rxpanel/cwpanel.c
EEC      = eepromcal/eepromcal.c rfpath/rfp_startup.c
BK       = bk4819/bk4819.c
RX4      = rfpath/rfp_exp4.c
TUN      = rfpath/rfp_tune.c
BRD      = rfpath/rfp_board.c
USBID    = usbid/usb_ident.c
MTR      = meters/meters.c
TXPR     = txprotect/txprotect.c
PWRT     = pwrtab/pwrtab.c
WTAB     = wattstab/wattstab.c
WSET     = wattset/wattset.c wattset/drivewin.c
RXV      = wattset/rxvolts.c
AMLN     = amlin/amlin.c $(WTAB)
PTTP     = pttpin/pttpin.c
TXSW     = txswitch/txswitch.c
OPR      = oproto/oproto.c
DMRP     = dmr/dmr_pkt.c dmr/dmr_call.c
RTSR     = rtsrule/rtsrule.c
CWPR     = cwprac/cwprac.c
BTM      = btmod/btmod.c
FMC      = fmchip/fmchip.c
CMP      = compass/compass.c
LGT      = lights/lights.c
MV       = mainview/mainview.c
UIK      = uikeys/uikeys.c
UIA      = uiapps/uiapps.c settings/settings.c fmapp/fmapp.c musicapp/musicapp.c keyerapp/keyerapp.c
UIM      = uimodes/uimodes.c
PWK      = power/power_key.c
VOX      = vox/vox.c
AFX      = audiofx/afx_eq.c audiofx/afx_comp.c audiofx/afx_bp.c
BPL      = bandpull/bandpull.c
OPC      = opctl/opctl.c
SCN      = scan/scan.c
SWS      = swrsweep/swrsweep.c
SWC      = sweepcalc/sweepcalc.c
MMP      = memmap/memmap.c
CUI      = chanui/chanui.c
# chanui's built-in channels; not in CUI, which test/pwr_old.sh builds from older commits too
WCN      = worldchan/worldchan.c worldchan/wc_table.c
CWT      = cwtext/cwtext.c cwtext/ita2.c
T9       = t9/t9.c t9/t9_words.c t9/t9_english.c
CHS      = chanstore/chanstore.c chanstore/chanimport.c chanstore/chs2.c
CST      = chansets/chansets.c
ARN      = arena/arena.c
WSPR     = wspr/wspr_enc.c wspr/wspr_rx.c
FX       = ft8/fx_engine.c ft8/fx_dec.c ft8/fx_code.c ft8/fx_tx.c ft8/fx_seq.c ft8/fx_ring.c ft8/fx_clock.c
FX_H     = ft8/fx.h ft8/fx_msg.h ft8/fx_seq.h ft8/fx_ring.h ft8/fx_clock.h ft8/fx_dec.h ft8/fx_code.h ft8/fx_run.h
JS8      = js8/js8_modem.c js8/js8_msg.c js8/js8_station.c
# JS8Call (submodule, GPLv3): its tables generated into build/, nothing copied
JS8_DIR  = third_party/js8call
JS8_TAB  = build/js8_tables.c
# ft8_lib (submodule, MIT): built from source, its own warnings not ours to fix
FTL_DIR  = third_party/ft8_lib
# gnu11: its message.c calls stpcpy (POSIX), hidden by plain c11
FTL_CFLAGS = -std=gnu11 -O2 -I$(FTL_DIR)
FTL      = $(addprefix $(FTL_DIR)/,ft8/constants.c ft8/crc.c ft8/decode.c ft8/encode.c ft8/ldpc.c ft8/message.c ft8/text.c fft/kiss_fft.c fft/kiss_fftr.c)
FTL_OBJ  = $(patsubst $(FTL_DIR)/%.c,build/ftl/%.o,$(FTL))
# codec2 (submodule, LGPL-2.1, tag 1.2.0): its library and host tools built
# from source with its own cmake into build/codec2-host, -j2 (shared machine)
C2_DIR   = third_party/codec2
C2_BUILD = build/codec2-host
C2_LIB   = $(C2_BUILD)/src/libcodec2.a
C2_TOOLS = $(C2_BUILD)/src/freedv_data_raw_tx $(C2_BUILD)/src/freedv_data_raw_rx $(C2_BUILD)/src/ch
PKT      = packet/afsk.c packet/ax25.c packet/kiss.c packet/aprs.c
KPT      = packet/kiss.c packet/kissport.c
BCN      = packet/beacon.c packet/aprs.c packet/ax25.c
NTX      = fsk/fsk.c navtex/navtex.c
DSCM     = fsk/fsk.c packet/afsk.c dsc/dsc.c
HELL     = hell/hell.c
DECRX    = decrx/decrx.c fsk/fsk.c packet/afsk.c packet/ax25.c navtex/navtex.c dsc/dsc.c hell/hell.c sstv/sstv.c sstv/sstv_rx.c wefax/wefax_rx.c
COD      = codec/wm8731.c codec/codec_bus.c codec/spkvol.c
# UHSDR's Si5351 driver from the fork (uhsdr/, gitignored): skipped when it isn't there
SI5351   ?= ../uhsdr/mchf-eclipse/drivers/ui/oscillator/osc_si5351a.c
SI5351_T = $(if $(wildcard $(SI5351)),build/test_si5351)
# osc-own: our Si5351 glue from the fork against UHSDR's driver: skipped when either isn't there
OSCG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_osc_glue.c
OSCG_T = $(if $(and $(wildcard $(OSCG_SRC)),$(wildcard $(SI5351))),build/test_osc_own)
# the fork's settings store (uhsdr/, gitignored), PMR-171 build: skipped when it isn't there
FLASH_SRC ?= ../uhsdr/mchf-eclipse/misc/v_eprom/uhsdr_flash.c
FLASH_T = $(if $(wildcard $(FLASH_SRC)),build/test_flash_store)
SR_UI ?= ../uhsdr/mchf-eclipse/drivers/ui/ui_driver.c
SR_T = $(if $(wildcard $(FLASH_SRC)),$(if $(wildcard $(SR_UI)),build/test_save_result))
# the fork's fault path and channel store glue (uhsdr/, gitignored): skipped when they aren't there
FAULT_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_fault.c
GLUE_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_chan_glue.c
FAULT_T = $(if $(wildcard $(FAULT_SRC)),build/test_fault)
GLUE_T = $(if $(wildcard $(GLUE_SRC)),build/test_chan_glue)
# the fork's TX policy glue (uhsdr/, gitignored): skipped when it isn't there
TXPG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txpolicy_glue.c
TXPG_T = $(if $(wildcard $(TXPG_SRC)),build/test_txp_glue)
# meter-glue-tests: the fork's meters glue with its TX protection glue (review-163 3, 4): skipped when it isn't there
MTRG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_meters_glue.c
TXPRG_SRC ?= $(dir $(MTRG_SRC))pmr171_txprotect_glue.c
MTRG_T = $(if $(wildcard $(MTRG_SRC)),build/test_meters_glue)
# the fork's VOX glue (uhsdr/, gitignored), built as is and with -DPMR171_RX_ONLY: skipped when it isn't there
VOXG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_vox_glue.c
USBA_SRC ?= ../uhsdr/mchf-eclipse/drivers/usb/app/usbd_audio_if.c
VOXG_T = $(if $(wildcard $(VOXG_SRC)),build/test_vox_glue build/test_vox_glue_rx)
# the fork's tuner glue, built with its relay writes on (PMR171_TUNER_RELAYS): skipped when it isn't there
TUNG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.c
TUNGR_T = $(if $(wildcard $(TUNG_SRC)),build/test_tuner_glue)
# the fork's noise blanker (uhsdr/, gitignored): skipped when it isn't there
NB_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_nb.c
NB_T = $(if $(wildcard $(NB_SRC)),build/test_nb build/test_lmsnr build/test_notch)
NOTCH_SRC ?= $(dir $(NB_SRC))pmr171_notch.c
LMSNR_SRC ?= $(dir $(NB_SRC))pmr171_lmsnr.c
# the fork's APRS send glue, built as is and with -DPMR171_RX_ONLY: skipped when it isn't there
APRSG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_aprs_glue.c
APRSG_T = $(if $(wildcard $(APRSG_SRC)),build/test_aprs_glue build/test_aprs_glue_rx)
APRSG_LIB = $(BCN) packet/afsk.c $(KPT) txrefuse/txrefuse.c
# the fork's FT8 and JS8 send glue, with the link's JS8_SEND case and caps cut from its oproto glue,
# built as is and with -DPMR171_RX_ONLY (no sign-compare: the radio's flags don't have it): skipped when they aren't there
FT8G_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_ft8_glue.c
JS8G_SRC ?= $(dir $(FT8G_SRC))pmr171_js8_glue.c
OPG_SRC  ?= $(dir $(FT8G_SRC))pmr171_oproto_glue.c
SENDG_T = $(if $(wildcard $(FT8G_SRC)),build/test_send_glue build/test_send_glue_rx)
# the fork's typed CW glue (uhsdr/, gitignored): skipped when it isn't there
CWG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_cwtext_glue.c
CWG_T = $(if $(wildcard $(CWG_SRC)),build/test_cwtext_glue build/test_cwtext_glue_rx)
# the fork's A-CALL glue (uhsdr/, gitignored), with the settings table and the link's walk: skipped when it isn't there (apps-join;
# no sign-compare or format-truncation: the radio's flags don't have them)
AGL_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_acall_glue.c
AGL_T = $(if $(wildcard $(AGL_SRC)),build/test_acall_glue)
# the fork's decoder text glue (uhsdr/, gitignored): skipped when it isn't there
KBDG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_kbdrx_glue.c
KBDG_T = $(if $(wildcard $(KBDG_SRC)),build/test_kbdrx_glue)
SETSG_T = $(if $(wildcard $(OPG_SRC)),build/test_setstate_glue build/test_undercover)
VFOG_T = $(if $(wildcard $(OPG_SRC)),build/test_vfoctl_glue)
HLOG_T = $(if $(wildcard $(OPG_SRC)),build/test_helloack_glue build/test_helloack_rx)
RSTG_T = $(if $(wildcard $(OPG_SRC)),build/test_restart_glue build/test_restart_save)
UIDRV_SRC ?= $(dir $(OPG_SRC))../ui/ui_driver.c
RMG_SRC ?= $(dir $(FT8G_SRC))../ui/radio_management.c
RMG_T = $(if $(wildcard $(RMG_SRC)),build/test_rmsteps_glue)
# tuner-floor: the watts of the tuner's lowest step (PwrWFloor, PwrWOn), cut out of the fork's file
ECG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_eepromcal_glue.c
ECG_T = $(if $(wildcard $(ECG_SRC)),build/test_pwrfloor_glue build/test_pwrcap_glue build/test_cplload_glue)
# watts-power: batch 11 as it was built, its own code out of git: it reads this build's store and channels
B11 ?= 4a008bef8cc4d0f137cc65cac75dd6564d6d7f1a
# watts-fix: v1.0-beta1-test.13 and test.14 too; test.13's own test cut only two functions, so test.14's harness cuts its code
OLD_b11 = $(B11)
OLD_t13 = $(shell git rev-parse -q --verify v1.0-beta1-test.13^{commit} 2>/dev/null)
OLD_t14 = $(shell git rev-parse -q --verify v1.0-beta1-test.14^{commit} 2>/dev/null)
OLD_t15 = $(shell git rev-parse -q --verify v1.0-beta1-test.15^{commit} 2>/dev/null)
OLD_t16 = $(shell git rev-parse -q --verify v1.0-beta1-test.16^{commit} 2>/dev/null)
OLD_H_t13 = $(OLD_t14)
# count-freeze: with NEED_TAGS=1 (tools/merge-check.sh) a missing tag of test.14 or test.15 fails the step-back tests; else they are skipped
NO_TAG = @echo "$(1): $(if $(NEED_TAGS),FAILED,skipped), the tag v1.0-beta1-test.$(2) is not in this clone"$(if $(NEED_TAGS),; exit 1)
B11_T = $(if $(ECG_T),$(if $(shell git cat-file -e $(B11) 2>/dev/null && echo y),build/pwrold_b11) $(if $(OLD_t15),build/pwrold_t15) $(if $(OLD_t14),build/pwrold_t14 $(if $(OLD_t13),build/pwrold_t13)))
# ptt-stops-send: set here, before the test rule reads it (set after it, the list got nothing and the test was run unbuilt)
PTTS_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_pttstop_glue.c
PTTS_T = $(if $(wildcard $(PTTS_SRC)),build/test_pttstop_glue)
# the tuner core and the resampler: read by rules above their own lines below
ATU      = tuner/tuner.c
RSM      = rsmp/rsmp.c
LKG_T = $(if $(wildcard $(OPG_SRC)),build/test_linkkeys_glue)
RFG_T = $(if $(wildcard $(OPG_SRC)),build/test_refuse_glue build/test_linktxoff_glue build/test_linkburst_glue)   # ft8-stall-4: the keyed refusals at their sites
# link-keyed-2: the link's streams (streams_poll) with the CDC ring's free count from the fork's usbd_cdc_if.c
USBC_SRC ?= $(dir $(OPG_SRC))../usb/app/usbd_cdc_if.c
STRG_T = $(if $(and $(wildcard $(OPG_SRC)),$(wildcard $(USBC_SRC))),build/test_streams_glue build/test_streams_rx build/test_streams_noaudio)
# sideband-free part 3: the MODE key glue's side functions (sb_now, sb_start, sb_set), cut out of the fork's file
MKG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_modekey_glue.c
CATG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_cat_glue.c
DECG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_dec_glue.c
MKG_T = $(if $(wildcard $(MKG_SRC)),build/test_modekey_glue build/test_modeset_glue)
# recall-keyed (#260): the channel glue's Tick, keys and scan stop while keyed, cut out, with the real chanui
CKG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_chanui_glue.c
CKG_T = $(if $(wildcard $(CKG_SRC)),build/test_chanui_keyed)
CATG_SRC ?= $(dir $(FT8G_SRC))pmr171_cat_glue.c
CATFG_T = $(if $(wildcard $(CATG_SRC)),build/test_catfreq_glue)
CHUIG_SRC ?= $(dir $(FT8G_SRC))pmr171_chanui_glue.c
RMG_SRC ?= $(dir $(FT8G_SRC))../ui/radio_management.c
CHRG_T = $(if $(wildcard $(CHUIG_SRC)),build/test_chanrecall_glue)
CATPG_T = $(if $(wildcard $(CATG_SRC)),build/test_catptt_glue build/test_ft817mode)
FT817_SRC ?= $(dir $(CATG_SRC))pmr171_ft817.c
CATDRV_SRC ?= $(dir $(CATG_SRC))../cat/cat_driver.c
SENDG_LIB = $(sort $(ARN) $(WSPR) wspr/wspr_tx.c uikeys/uikeys.c build/wspr_src.c sbflip/sbflip.c $(FX) ft8/fx_run.c $(FTL_OBJ) $(JS8) $(JS8_TAB) js8/js8_run.c $(OPR) txrefuse/txrefuse.c $(TXP))

# A test binary or object is rebuilt when a header or source it read changes: its compile
# also writes build/<output>.d (tools/ccdep.sh, the second preprocess-only run, since -MMD
# keeps only the last source of a compile-and-link command), and those are read back here.
override CC_DEP := sh $(CURDIR)/../tools/ccdep.sh $(CC)
build/test_% build/ftl/%.o build/mono/%.o build/ft2ref/%.o: override CC := $(CC_DEP)
# A .d file from before 23 Dec 2026 put included .c files in $^: it and its output are removed, to build afresh.
DEP_D   := $(wildcard build/*.d build/*/*.d build/*/*/*.d)
DEP_OLD := $(if $(DEP_D),$(shell grep -L '\.deps\.h:' $(DEP_D) /dev/null | grep -E '^build/(test_|ftl/|mono/|ft2ref/)'))
$(if $(DEP_OLD),$(shell rm -f $(DEP_OLD) $(DEP_OLD:.d=)))
-include $(filter-out $(DEP_OLD),$(DEP_D))

.PHONY: test check clean hamlib decoders-table decoders-size ft8-table codec2-host datac-table ft8-size wspr-table js8-table js8-size packet-table packet-size scan-size cwtext-size t9-size t9-table
# tx-timer-long: a send's own limit is the WSPR sender's alone
test: run-sendlimit
.PHONY: run-sendlimit
run-sendlimit:
	@! grep -rl 'Pmr171TxProtect_SendLimit(' --include='*.c' $(dir $(TXPRG_SRC)).. | grep -vE '/pmr171_(txprotect|wspr)_glue\.c$$' \
	  || { echo "tx-timer-long: only the WSPR sender may call Pmr171TxProtect_SendLimit"; exit 1; }

test: build/test_rxsql build/test_usercal build/test_swrchart build/test_relaytry build/test_devpeek build/test_scrread build/test_drivewin build/test_wattstab_bad build/test_band4m build/test_band4m_on build/test_wattset build/test_cat build/test_calhold build/test_txpolicy build/test_txpath build/test_calib build/test_expander build/test_rfpath build/test_keys build/test_spipll build/test_eepromcal build/test_bk4819 build/test_exp4 build/test_tune build/test_board build/test_usbid build/test_meters build/test_codec build/test_spkvol build/test_txprotect build/test_pwrtab build/test_wattstab build/test_txpforce build/test_txrefuse build/test_oproto build/test_opiq build/test_rtsrule build/test_cwprac build/test_opctl build/test_rxpanel build/test_cwpanel build/test_packet build/test_kissport build/test_usbq build/test_beacon build/test_scan build/test_memmap build/test_cwtext build/test_acall build/test_t9 build/test_chanstore build/test_chansets build/test_chanui build/test_arena build/test_datac build/test_wspr build/test_js8 build/test_ft8 build/test_sbflip build/test_fxring build/test_fxclock build/test_fxrun build/test_js8run $(SI5351_T) $(FLASH_T) $(SR_T) $(FAULT_T) $(GLUE_T) $(TXPG_T) $(MTRG_T) $(VOXG_T) $(NB_T) $(APRSG_T) $(SENDG_T) $(PTTS_T) $(CWG_T) $(AGL_T) $(KBDG_T) $(SETSG_T) $(VFOG_T) $(HLOG_T) $(RSTG_T) $(RMG_T) $(ECG_T) $(B11_T) $(MKG_T) $(CKG_T) $(LKG_T) $(STRG_T) $(CATFG_T) $(CATPG_T) $(TUNGR_T) build/test_btmod build/test_btmod_rx build/test_btcat build/test_menuwalk build/test_opports build/test_fmchip build/test_fmapp build/test_musicapp build/test_keyerapp build/test_lights build/test_power build/test_vox build/test_bandpull build/test_navtex build/test_dsc build/test_hell build/test_decrx build/test_gps build/test_mainview build/test_wfrows build/test_uikeys build/test_uikeys_rxonly build/test_uiapps build/test_settings build/test_fwupdate build/test_serupd build/test_diaglink build/test_uimodes build/test_uimodes_rxonly build/test_spidma build/test_scrhold build/test_uitime build/test_cpuload build/test_filtsel build/test_swrsweep build/test_sweepcalc build/test_sat build/test_audiofx build/test_afxcomp build/test_afxbp build/test_cwfilt build/test_pttpin build/test_txswitch build/test_txswitch_fill build/test_keyup_ops build/test_rfp_startup build/test_compass build/test_txcarrier build/test_dmr build/test_bandfollow build/test_chs2 $(CHRG_T) build/test_ft817ee build/test_ft817ee_boot build/test_ft817ee_uhsdr $(RFG_T)
	./build/test_cat
	./build/test_calhold
	./build/test_txpolicy
	./build/test_band4m
	./build/test_band4m_on
	./build/test_txpath
	./build/test_calib
	./build/test_expander
	./build/test_rfpath
	./build/test_keys
	./build/test_spipll
	./build/test_eepromcal
	./build/test_rfp_startup
	./build/test_bandfollow
	./build/test_keyup_ops
	./build/test_bk4819
	./build/test_txcarrier
	./build/test_exp4
	./build/test_tune
	./build/test_board
	./build/test_usbid
	./build/test_meters
	./build/test_codec
	./build/test_spkvol
	./build/test_txprotect
	./build/test_txpforce
	./build/test_pwrtab
	timeout 300 ./build/test_wattstab
	timeout 300 ./build/test_wattstab_bad
	timeout 300 ./build/test_wattset
	timeout 300 ./build/test_drivewin
	python3 -I ../tools/watts/gen_table.py build/wattstab_data.h && cmp build/wattstab_data.h wattstab/wattstab_data.h && echo "watts table: a rebuild matches wattstab_data.h"
	./build/test_txrefuse
	./build/test_pttpin
	./build/test_txswitch
	./build/test_txswitch_fill
	./build/test_swrsweep
	./build/test_swrchart
	./build/test_sweepcalc
	./build/test_oproto
	./build/test_opiq
	./build/test_dmr
	./build/test_menuwalk
	./build/test_ft817ee
	./build/test_ft817ee_boot
	./build/test_ft817ee_uhsdr
	./build/test_rtsrule
	./build/test_cwprac
	./build/test_rxsql
	$(if $(RXSQL_T),./build/test_rxsql_glue)
	./build/test_usercal
	./build/test_lights
	./build/test_mainview
	./build/test_wfrows
	./build/test_uikeys
	./build/test_uikeys_rxonly
	./build/test_uiapps
	./build/test_settings
	./build/test_fwupdate
	./build/test_serupd
	./build/test_diaglink
	$(if $(FWUG_T),timeout 300 ./build/test_fwupdate_glue,@echo "fwupdate glue: skipped, no $(FWUG_SRC)")
	./build/test_devpeek
	./build/test_relaytry
	./build/test_scrread
	./build/test_uimodes
	./build/test_uimodes_rxonly
	./build/test_spidma
	./build/test_scrhold
	./build/test_uitime
	$(if $(SR_T),./build/test_save_result,@echo "save result: skipped, no $(SR_UI)")
	./build/test_cpuload
	./build/test_filtsel
	./build/test_power
	./build/test_vox
	./build/test_audiofx
	./build/test_afxcomp
	./build/test_afxbp
	./build/test_cwfilt
	./build/test_bandpull
	./build/test_btmod
	./build/test_btmod_rx
	timeout 300 ./build/test_btcat
	timeout 300 ./build/test_fmchip
	timeout 300 ./build/test_compass
	timeout 300 ./build/test_fmapp
	timeout 300 ./build/test_musicapp
	timeout 300 ./build/test_keyerapp
	timeout 300 ./build/test_opctl
	timeout 300 ./build/test_opports
	./build/test_rxpanel
	./build/test_cwpanel
	timeout 900 ./build/test_packet
	timeout 300 ./build/test_kissport
	timeout 300 ./build/test_usbq
	timeout 300 ./build/test_beacon
	timeout 900 ./build/test_navtex
	timeout 900 ./build/test_dsc
	timeout 900 ./build/test_decrx
	timeout 300 ./build/test_gps
	timeout 300 ./build/test_sat
	timeout 600 ./build/test_hell
	timeout 300 ./build/test_scan
	timeout 300 ./build/test_memmap
	timeout 300 ./build/test_chanui
	timeout 300 ./build/test_cwtext
	timeout 300 ./build/test_acall
	$(if $(AGL_T),timeout 300 ./build/test_acall_glue)
	timeout 300 ./build/test_t9
	python3 -I ../tools/t9/gen_table.py build/t9_english.c && cmp build/t9_english.c t9/t9_english.c && echo "t9 table: a rebuild matches t9_english.c"
	timeout 900 ./build/test_chanstore
	timeout 900 ./build/test_chs2   # store-v3: 457 s on a loaded machine (11 Dec 2026)
	timeout 300 ./build/test_chansets
	timeout 150 ./build/test_arena
	timeout 900 ./build/test_datac
	timeout 900 ./build/test_wspr
	timeout 900 ./build/test_ft8
	timeout 600 ./build/test_fxdec
	@if [ "$$(ulimit -v)" = unlimited ]; then $(MAKE) -s run-fxdec-san; \
	else echo "test_fxdec_san: not run under an address-space limit; make run-fxdec-san runs it"; fi
	timeout 600 ./build/test_sbflip
	timeout 150 ./build/test_fxring
	timeout 150 ./build/test_fxclock
	timeout 150 ./build/test_fxrun
	timeout 900 ./build/test_js8
	timeout 900 ./build/test_js8_words
	timeout 150 ./build/test_js8_ui
	timeout 150 ./build/test_js8run
	timeout 600 ./build/test_js8_state
	timeout 900 ./build/test_js8_all
	timeout 150 ./build/test_js8_compose
	$(if $(SI5351_T),./build/test_si5351,@echo "si5351: skipped, no $(SI5351)")
	$(if $(FLASH_T),./build/test_flash_store,@echo "flash store: skipped, no $(FLASH_SRC)")
	$(if $(FAULT_T),timeout 300 ./build/test_fault,@echo "fault: skipped, no $(FAULT_SRC)")
	$(if $(GLUE_T),timeout 600 ./build/test_chan_glue,@echo "chan glue: skipped, no $(GLUE_SRC)")
	$(if $(TXPG_T),timeout 300 ./build/test_txp_glue,@echo "txp glue: skipped, no $(TXPG_SRC)")
	$(if $(MTRG_T),timeout 300 ./build/test_meters_glue,@echo "meters glue: skipped, no $(MTRG_SRC)")
	$(if $(VOXG_T),timeout 300 ./build/test_vox_glue,@echo "vox glue: skipped, no $(VOXG_SRC)")
	$(if $(VOXG_T),timeout 300 ./build/test_vox_glue_rx,@echo "vox glue rx-only: skipped, no $(VOXG_SRC)")
	$(if $(TUNGR_T),timeout 300 ./build/test_tuner_glue,@echo "tuner glue: skipped, no $(TUNG_SRC)")
	$(if $(NB_T),timeout 300 ./build/test_nb,@echo "noise blanker: skipped, no $(NB_SRC)")
	$(if $(NB_T),timeout 300 ./build/test_lmsnr,@echo "LMS NR: skipped, no $(NB_SRC)")
	$(if $(NB_T),timeout 300 ./build/test_notch,@echo "manual notch: skipped, no $(NB_SRC)")
	$(if $(APRSG_T),timeout 300 ./build/test_aprs_glue,@echo "aprs glue: skipped, no $(APRSG_SRC)")
	$(if $(APRSG_T),timeout 300 ./build/test_aprs_glue_rx,@echo "aprs glue rx-only: skipped, no $(APRSG_SRC)")
	$(if $(PTTS_T),timeout 300 ./build/test_pttstop_glue,@echo "pttstop: skipped, no $(PTTS_SRC)")
	$(if $(SENDG_T),timeout 900 ./build/test_send_glue --wspr,@echo "WSPR send: skipped, no $(FT8G_SRC)")
	$(if $(SENDG_T),timeout 900 ./build/test_send_glue,@echo "send glue: skipped, no $(FT8G_SRC)")
	$(if $(SENDG_T),timeout 300 ./build/test_send_glue_rx,@echo "send glue rx-only: skipped, no $(FT8G_SRC)")
	$(if $(CWG_T),timeout 300 ./build/test_cwtext_glue,@echo "cwtext glue: skipped, no $(CWG_SRC)")
	$(if $(CWG_T),timeout 300 ./build/test_cwtext_glue_rx,@echo "cwtext glue rx-only: skipped, no $(CWG_SRC)")
	$(if $(KBDG_T),timeout 300 ./build/test_kbdrx_glue,@echo "kbdrx glue: skipped, no $(KBDG_SRC)")
	$(if $(RSTG_T),timeout 300 ./build/test_restart_glue,@echo "restart glue: skipped, no $(OPG_SRC)")
	$(if $(RSTG_T),timeout 300 ./build/test_restart_save,@echo "restart save: skipped, no $(OPG_SRC)")
	$(if $(SETSG_T),timeout 300 ./build/test_setstate_glue,@echo "setstate glue: skipped, no $(OPG_SRC)")
	$(if $(RMG_T),timeout 300 ./build/test_rmsteps_glue,@echo "rmsteps glue: skipped, no $(RMG_SRC)")
	$(if $(ECG_T),timeout 300 ./build/test_pwrfloor_glue build/pwr_forms.txt,@echo "pwrfloor glue: skipped, no $(ECG_SRC)")
	$(if $(ECG_T),timeout 300 ./build/test_pwrcap_glue,@echo "pwrcap glue: skipped, no $(ECG_SRC)")
	$(if $(filter %_b11,$(B11_T)),timeout 300 ./build/pwrold_b11 build/pwr_forms.txt,@echo "pwr b11: skipped, commit $(B11) not in this clone")
	$(if $(filter %_t15,$(B11_T)),timeout 300 ./build/pwrold_t15 build/pwr_forms.txt,$(call NO_TAG,pwr t15,15))
	$(if $(filter %_t14,$(B11_T)),timeout 300 ./build/pwrold_t14 build/pwr_forms.txt,$(call NO_TAG,pwr t14,14))
	$(if $(filter %_t13,$(B11_T)),timeout 300 ./build/pwrold_t13 build/pwr_forms.txt,@echo "pwr t13: skipped, its tag not in this clone")
	$(if $(ECG_T),timeout 300 ./build/test_cplload_glue,@echo "cplload glue: skipped, no $(ECG_SRC)")
	$(if $(SETSG_T),timeout 300 ./build/test_undercover,@echo "undercover: skipped, no $(OPG_SRC)")
	$(if $(VFOG_T),timeout 300 ./build/test_vfoctl_glue,@echo "vfoctl glue: skipped, no $(OPG_SRC)")
	$(if $(HLOG_T),timeout 300 ./build/test_helloack_glue,@echo "helloack glue: skipped, no $(OPG_SRC)")
	$(if $(HLOG_T),timeout 300 ./build/test_helloack_rx,@echo "helloack glue: skipped, no $(OPG_SRC)")
	$(if $(MKG_T),timeout 300 ./build/test_modekey_glue,@echo "modekey glue: skipped, no $(MKG_SRC)")
	$(if $(MKG_T),timeout 300 ./build/test_modeset_glue,@echo "modeset glue: skipped, no $(MKG_SRC)")
	$(if $(CKG_T),timeout 300 ./build/test_chanui_keyed,@echo "chanui keyed: skipped, no $(CKG_SRC)")
	$(if $(LKG_T),timeout 300 ./build/test_linkkeys_glue,@echo "link keys glue: skipped, no $(OPG_SRC)")
	$(if $(RFG_T),timeout 300 ./build/test_refuse_glue,@echo "refuse glue: skipped, no $(OPG_SRC)")
	$(if $(RFG_T),timeout 300 ./build/test_linktxoff_glue,@echo "link TX off: skipped, no $(OPG_SRC)")
	$(if $(RFG_T),timeout 300 ./build/test_linkburst_glue,@echo "link burst: skipped, no $(OPG_SRC)")
	$(if $(STRG_T),timeout 300 ./build/test_streams_glue,@echo "streams glue: skipped, no $(OPG_SRC) or $(USBC_SRC)")
	$(if $(STRG_T),timeout 300 ./build/test_streams_rx && timeout 300 ./build/test_streams_noaudio)
	$(if $(CATFG_T),timeout 300 ./build/test_catfreq_glue,@echo "catfreq glue: skipped, no $(CATG_SRC)")
	$(if $(CHRG_T),timeout 300 ./build/test_chanrecall_glue,@echo "chanrecall glue: skipped, no $(CHUIG_SRC)")
	$(if $(CATPG_T),timeout 300 ./build/test_catptt_glue,@echo "catptt glue: skipped, no $(CATG_SRC)")
	$(if $(CATPG_T),timeout 300 ./build/test_ft817mode,@echo "ft817mode: skipped, no $(CATG_SRC)")

check:
	$(CC) $(CFLAGS) -fsyntax-only $(CORE) $(TXP) $(CAL) $(EXP) $(RFP) $(SIP) $(KEY) $(SPL) $(EEC) $(BK) $(RX4) $(TUN) $(BRD) $(USBID) $(MTR) $(COD) $(TXPR) $(PTTP) $(TXSW) $(OPR) $(RTSR) $(OPC) $(RXP) $(PKT) $(SCN) $(SWS) $(SWC) $(MMP) $(CWT) $(CHS) $(CST) $(T9) $(ARN) $(WSPR) $(FX) $(BTM) $(FMC) $(LGT) $(MV) $(UIA) $(UIM) $(PWK) $(VOX) $(BPL) $(NTX) dsc/dsc.c $(HELL) decrx/decrx.c gps/gps.c sat/sat.c sat/sat_look.c menuwalk/menuwalk.c spidma/spidma.c $(AFX) $(DMRP)
	@echo "cores compile clean"

build/test_cat: $(CORE) $(TXP) test/test_cat.c | build
	$(CC) $(CFLAGS) $^ -o $@

B4M      = $(TXP) $(BRD) $(TXPR) $(MTR) $(EXP) $(EEC) $(RFP) $(TXSW) $(UIK) $(KEY) $(UIM) rxpanel/rxpanel.c rxpanel/cwpanel.c
build/test_band4m: $(B4M) test/test_band4m.c $(FTLOAD) | build
	$(CC) $(CFLAGS) $^ -o $@ -lm
build/test_band4m_on: $(B4M) test/test_band4m.c $(FTLOAD) | build
	$(CC) $(CFLAGS) -DTXP_4M_TX=1 $^ -o $@ -lm
build/test_txpolicy: $(TXP) $(BRD) $(TXPR) $(MTR) $(EXP) $(EEC) test/test_txpolicy.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm
# the hardware bound by model and variant, over a table with a made-up second model
test: run-txbound
.PHONY: run-txbound
run-txbound: build/test_txbound
	./build/test_txbound
build/test_txbound: txpolicy/txpolicy.c $(BRD) $(RFP) $(EXP) test/test_txbound.c txpolicy/txpolicy_plans.c txpolicy/txpolicy.h | build
	$(CC) $(CFLAGS) $(filter-out %_plans.c %.h,$^) -o $@
build/test_calhold: cat/cal_hold.c test/test_calhold.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_txpath: $(TXP) $(EXP) $(RFP) test/test_txpath.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_calib: $(CAL) test/test_calib.c | build
	$(CC) $(CFLAGS) $^ -o $@

FRONT_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_expander_glue.c
build/test_expander: $(EXP) $(RFP) $(RX4) $(BRD) rfpath/rfp_relays.c test/test_expander.c $(wildcard $(FRONT_SRC)) test/glue_cut.awk | build
	[ ! -f $(FRONT_SRC) ] || awk -f test/glue_cut.awk -v re='^static uint32_t front_ms;|^static uint8_t front_asked;|^void Pmr171Expander_Front(On|Retry)[(]' $(FRONT_SRC) > build/front_fn.c
	$(CC) $(CFLAGS) $(if $(wildcard $(FRONT_SRC)),-DFRONT_FN='"$(abspath build/front_fn.c)"') $(filter-out $(FRONT_SRC) test/glue_cut.awk,$^) -o $@

build/test_compass: $(CMP) test/test_compass.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm

build/test_fmchip: $(FMC) $(EXP) $(EEC) $(BTM) test/test_fmchip.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_musicapp: musicapp/musicapp.c $(BTM) $(KPT) test/test_musicapp.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_keyerapp: keyerapp/keyerapp.c keyerapp/keyerapp.h test/test_keyerapp.c | build
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@

build/test_fmapp: fmapp/fmapp.c settings/settings.c $(FMC) $(EXP) $(EEC) test/test_fmapp.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_rfpath: $(EXP) $(RFP) test/test_rfpath.c | build
	$(CC) $(CFLAGS) $^ -o $@

# usb-kbd: a USB keyboard's keys, and the text entries it types into
UKB_T = $(sort $(filter %.c %.o,$(KEY) $(KSC) keyslot/keyslot.c $(CRY) $(UIA) $(UIK) $(MONO_OBJ) $(T9) cwtext/ita2.c rxpanel/rxpanel.c rxpanel/cwpanel.c))
# and the questions only the radio's own keys answer, over the glue's own text
UKA_D = ../uhsdr/mchf-eclipse/drivers/pmr171
UKA_T = $(if $(wildcard $(UKA_D)/pmr171_usbkbd_glue.c),build/test_kbdask)
test: run-usbkbd
.PHONY: run-usbkbd
run-usbkbd: build/test_usbkbd $(UKA_T)
	./build/test_usbkbd
	$(if $(UKA_T),timeout 300 ./build/test_kbdask,@echo "kbdask: skipped, no $(UKA_D)")
build/test_keys: $(KEY) test/test_keys.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_spipll: $(SPL) test/test_spipll.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_eepromcal: $(EXP) $(EEC) $(MTR) test/test_eepromcal.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm

build/test_bk4819: $(BK) test/test_bk4819.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_txcarrier: txcarrier/txcarrier.c $(BK) $(SIP) $(EXP) $(EEC) $(MTR) test/test_txcarrier.c | build
	$(CC) $(CFLAGS) -Itxcarrier -Imeters $^ -o $@ -lm

build/test_exp4: $(EXP) $(RFP) $(RX4) test/test_exp4.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_tune: $(EXP) $(RFP) $(TUN) $(SPL) $(TXP) test/test_tune.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_board: $(BRD) $(EXP) $(RFP) test/test_board.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_usbid: $(USBID) test/test_usbid.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_meters: $(MTR) test/test_meters.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm
build/test_keyup_ops: $(TXSW) $(EEC) softi2c/softi2c.c test/test_keyup_ops.c test/keyup_ops_recorded.h | build
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@

build/test_rfp_startup: $(EEC) $(EXP) $(BRD) $(RFP) test/test_rfp_startup.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_bandfollow: test/test_bandfollow.c $(EXP) $(RFP) rfpath/bandfollow.h | build
	$(CC) $(CFLAGS) test/test_bandfollow.c $(EXP) $(RFP) -o $@

build/test_txswitch: $(TXSW) test/test_txswitch.c | build
	$(CC) $(CFLAGS) $^ -o $@

# the PMR-171 row filled with made-up values, each entry by its one line (txswitch.c)
TXSW_FILL = -D'PMR171_DAC_ROLES=1,2u,1u' -D'PMR171_DAC_HF=1,40u,200u' -D'PMR171_DAC_VU=1,30u,100u' \
            -DPMR171_TUNER_SOURCE=1 -DPMR171_SKIP_FLAG=1
build/test_txswitch_fill: $(TXSW) test/test_txswitch_fill.c | build
	$(CC) $(CFLAGS) $(TXSW_FILL) $^ -o $@

build/test_pttpin: $(PTTP) test/test_pttpin.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_pwrtab: $(PWRT) $(EXP) $(EEC) test/test_pwrtab.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm

build/test_wattset: $(WSET) $(RXV) $(WTAB) $(PWRT) $(EXP) $(EEC) test/test_wattset.c | build
	$(CC) $(CFLAGS) -Iwattset -Iwattstab $^ -Wl,--wrap=wattstab_drive -o $@ -lm

build/test_drivewin: wattset/drivewin.c wattset/drivewin.h $(WTAB) $(PWRT) $(EXP) $(EEC) test/test_drivewin.c | build
	$(CC) $(CFLAGS) -Iwattset -Iwattstab $(filter %.c,$^) -o $@ -lm

# join-5: the same code over a copy of the table the test may spoil
build/test_wattstab_bad: $(WTAB) wattstab/wattstab_data.h wattstab/wattstab.h $(WSET) $(PWRT) $(EXP) $(EEC) test/test_wattstab_bad.c | build
	sed 's/^WATTSTAB_BANK2 static const wattstab_band_t/static wattstab_band_t/' wattstab/wattstab_data.h > build/wattstab_rw.h
	@test "$$(grep -c '^static wattstab_band_t wattstab_rows' build/wattstab_rw.h)" = 1 || { echo "wattstab: the table not found"; exit 1; }
	sed 's/"wattstab_data.h"/"wattstab_rw.h"/' $(WTAB) > build/wattstab_rw.c
	$(CC) $(CFLAGS) -Iwattset -Iwattstab -DRW='"$(abspath build/wattstab_rw.c)"' test/test_wattstab_bad.c $(WSET) $(PWRT) $(EXP) $(EEC) -o $@ -lm

build/test_wattstab: $(WTAB) test/test_wattstab.c | build
	$(CC) $(CFLAGS) -Iwattstab $^ -o $@ -lm

build/test_txprotect: $(TXPR) $(MTR) $(EXP) $(EEC) $(TXP) test/test_txprotect.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm

RM_SRC ?= ../uhsdr/mchf-eclipse/drivers/ui/radio_management.c   # as below: set here, before the rule reads it
build/txpforce_req.c: $(RM_SRC) | build
	awk '/^void RadioManagement_Request_TxOn\(\)/{p=1} p{print} p&&/^}/{exit}' $< > $@
	@test "$$(grep -c '^void RadioManagement_Request_TxOn()' $@)" = 1 || { echo "txpforce: Request_TxOn not found in $(RM_SRC)"; exit 1; }
build/test_txpforce: $(TXPR) $(MTR) txrefuse/txrefuse.c test/test_txpforce.c txprotect/txpforce.h build/txpforce_req.c | build
	$(CC) $(CFLAGS) -Itxrefuse -DREQ_FRAG='"$(abspath build/txpforce_req.c)"' $(TXPR) $(MTR) txrefuse/txrefuse.c test/test_txpforce.c -o $@ -lm

build/test_txsweep: $(TXP) $(EXP) $(EEC) $(TXSW) txcarrier/txcarrier.c $(BK) $(SIP) test/test_txsweep.c | build
	$(CC) $(CFLAGS) -Itxcarrier $^ -o $@ -lm
run-txsweep: build/test_txsweep
	./build/test_txsweep
test: run-txsweep
# cat-modes: every mode set by CAT 0x0A and the link, read back by both
test: run-catmode
run-catmode: build/test_catmode
	timeout 300 ./build/test_catmode
build/test_catmode: $(CORE) $(TXP) test/test_catmode.c | build
	$(CC) $(CFLAGS) $^ -o $@

# cat-modes: the fork's key-up refusal chain (radio_management.c, uhsdr/, gitignored), cut out of its
# text and run over stubs: skipped when it isn't there
RM_SRC ?= ../uhsdr/mchf-eclipse/drivers/ui/radio_management.c
TXCH_T = $(if $(wildcard $(RM_SRC)),build/test_txchain)
# dial-fix-2: the power factor by the TX frequency's band (RadioManagement_SetBandPowerFactor), cut out the same way
VUPW_T = $(if $(wildcard $(RM_SRC)),build/test_vupower)
test: run-vupower
run-vupower: $(VUPW_T)
	$(if $(VUPW_T),timeout 300 ./build/test_vupower,@echo "vupower: skipped, no $(RM_SRC)")
build/test_vupower: test/test_vupower.c $(RM_SRC) | build
	awk '/^static bool RadioManagement_SetBandPowerFactor\(/{p=1} p{print} p&&/^}/{exit}' $(RM_SRC) > build/vupower_fn.c
	$(CC) $(CFLAGS) -DPMR171_BOARD -DVUPOWER='"$(abspath build/vupower_fn.c)"' test/test_vupower.c -o $@
# fix-333-11 (review-333-4 M1): Pmr171EepromCal_VuFactor cut from its glue, with the real TX and V/UHF rows
VUF_SRC = $(dir $(OPG_SRC))pmr171_eepromcal_glue.c
VUF_T = $(if $(wildcard $(VUF_SRC)),build/test_vufactor)
test: run-vufactor
run-vufactor: $(VUF_T)
	$(if $(VUF_T),timeout 60 ./build/test_vufactor,@echo "vufactor: skipped, no $(VUF_SRC)")
build/test_vufactor: test/test_vufactor.c $(VUF_SRC) $(TXSW) $(EXP) $(EEC) $(MTR) | build
	awk '/^int Pmr171EepromCal_VuFactor\(/{p=1} p{print} p&&/^}/{exit}' $(VUF_SRC) > build/vufactor_fn.c
	$(CC) $(CFLAGS) -DVUFACTOR='"$(abspath build/vufactor_fn.c)"' test/test_vufactor.c $(TXSW) $(EXP) $(EEC) $(MTR) -o $@ -lm
test: run-txchain
run-txchain: $(TXCH_T)
	$(if $(TXCH_T),timeout 300 ./build/test_txchain,@echo "txchain: skipped, no $(RM_SRC)")
build/txchain_frag.c: $(RM_SRC) | build
	awk -v f="$(abspath $(RM_SRC))" -f tools/txchain_cut.awk $< > $@
build/test_txchain: test/test_txchain.c build/txchain_frag.c txrefuse/txrefuse.c | build
	@test "$$(grep -c 'Pmr171TxRefuse_Note(why)' build/txchain_frag.c)" = 1 || { echo "txchain: the chain's text not found in $(RM_SRC)"; exit 1; }
	awk '/^void RadioManagement_SwitchTxRx\(/{p=1} p&&/^}/{exit} p&&/^ *(keyup_by|tx_by) = /' $(RM_SRC) > build/txchain_latch.c
	@test "$$(grep -c . build/txchain_latch.c)" = 2 || { echo "txchain: the source's latch not found in $(RM_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -DFRAG='"$(abspath build/txchain_frag.c)"' -DLATCH='"$(abspath build/txchain_latch.c)"' test/test_txchain.c txrefuse/txrefuse.c -o $@

# cw-r-cat: CW has no side.  The FT-817 CAT mode set and read (cat_driver.c) and the CW sideband
# and alternate-mode code (radio_management.c), cut out of their text, built with and without -DPMR171_BOARD
CAT817_SRC ?= ../uhsdr/mchf-eclipse/drivers/cat/cat_driver.c
CWS_T = $(if $(wildcard $(RM_SRC)),build/test_cwside build/test_cwside_other)
test: run-cwside
run-cwside: $(CWS_T)
	$(if $(CWS_T),timeout 300 ./build/test_cwside && timeout 300 ./build/test_cwside_other,@echo "cwside: skipped, no $(RM_SRC)")
build/cwside_rm.c: $(RM_SRC) | build
	awk '/^(bool RadioManagement_CalculateCWSidebandMode|uint32_t RadioManagement_NextAlternativeDemodMode)\(/{p=1; sub(/\(\)$$/,"(void)")} p{print} p&&/^}/{p=0}' $< > $@
	@test "$$(grep -c '^[a-z0-9_]* RadioManagement_' $@)" = 2 || { echo "cwside: the two functions not found in $(RM_SRC)"; exit 1; }
build/cwside_set.c: $(CAT817_SRC) | build
	awk '/case FT817_MODE_SET:/{p=1} p&&/case FT817_PTT_ON:/{exit} p{print}' $< > $@
	@test "$$(grep -c 'new_cwlsb' $@)" -ge 3 || { echo "cwside: the FT-817 mode set not found in $(CAT817_SRC)"; exit 1; }
build/cwside_read.c: $(CAT817_SRC) | build
	awk '/case FT817_GET_FREQ:/{g=1} g&&/switch\(ts.dmod_mode\)/{p=1} p{print} p&&/bc = 5;/{exit}' $< > $@
	@test "$$(grep -c 'resp.4. = 2\|resp.4. = Pmr171Cat_CwCode' $@)" = 2 || { echo "cwside: the FT-817 mode read not found in $(CAT817_SRC)"; exit 1; }
CWS_FRAGS = -DRM_FRAG='"$(abspath build/cwside_rm.c)"' -DCAT_SET='"$(abspath build/cwside_set.c)"' -DCAT_READ='"$(abspath build/cwside_read.c)"'
build/test_cwside: test/test_cwside.c build/cwside_rm.c build/cwside_set.c build/cwside_read.c | build
	$(CC) $(CFLAGS) -DPMR171_BOARD $(CWS_FRAGS) test/test_cwside.c -lm -o $@
build/test_cwside_other: test/test_cwside.c build/cwside_rm.c build/cwside_set.c build/cwside_read.c | build
	$(CC) $(CFLAGS) $(CWS_FRAGS) test/test_cwside.c -lm -o $@
# chan-txoff-2 (review-251 F1): ChangeFrequency's keyed move, cut out of the fork's radio_management.c
TXMV_T = $(if $(wildcard $(RM_SRC)),build/test_txmove)
test: run-txmove
.PHONY: run-txmove
run-txmove: $(TXMV_T)
	$(if $(TXMV_T),timeout 300 ./build/test_txmove,@echo "txmove: skipped, no $(RM_SRC)")
build/txmove_frag.c: $(RM_SRC) tools/txmove_cut.awk | build
	awk -v f="$(abspath $(RM_SRC))" -f tools/txmove_cut.awk $< > $@
build/test_txmove: test/test_txmove.c build/txmove_frag.c | build
	@test "$$(grep -c 'Pmr171ChanUi_TxOff()' build/txmove_frag.c)" = 1 || { echo "txmove: the keyed move's text not found in $(RM_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -Itxpolicy -Itxrefuse -DFRAG='"$(abspath build/txmove_frag.c)"' test/test_txmove.c txrefuse/txrefuse.c -o $@

# the receive LO after a dial move while transmitting: the frequency change as it is built, cut out of radio_management.c
RXLO_T = $(if $(wildcard $(RM_SRC)),build/test_rxlo)
test: run-rxlo
.PHONY: run-rxlo
run-rxlo: $(RXLO_T)
	$(if $(RXLO_T),timeout 300 ./build/test_rxlo,@echo "rxlo: skipped, no $(RM_SRC)")
build/test_rxlo: test/test_rxlo.c $(RM_SRC) | build
	awk '/^static bool radioManagement_rx_lo_stale;/{print} /^(uint32_t RadioManagement_Dial2TuneFrequency|bool RadioManagement_ChangeFrequency)\(/{p=1;n++} p{print} p&&/^}/{p=0} END{exit n!=2}' $(RM_SRC) > build/rxlo_frag.c || { echo "rxlo: the frequency change not found in $(RM_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -DFRAG='"$(abspath build/rxlo_frag.c)"' test/test_rxlo.c -o $@

# the start of an RTTY send: the modulator's own text over empty headers, into decrx's decoder
RTTYT_SRC = $(dir $(RM_SRC))../audio/rtty.c
RTTYT_T = $(if $(wildcard $(RTTYT_SRC)),build/test_rttytx)
test: run-rttytx
.PHONY: run-rttytx
run-rttytx: $(RTTYT_T)
	$(if $(RTTYT_T),timeout 600 ./build/test_rttytx,@echo "rttytx: skipped, no $(RTTYT_SRC)")
build/test_rttytx: test/test_rttytx.c $(RTTYT_SRC) $(RTTYT_SRC:.c=.h) $(RM_SRC) decrx/rttyrx.c decrx/cwrx.c decrx/textrx.h | build
	@test "$$(grep -c 'Rtty_Modulator_StartTX();' $(RM_SRC))" = 1 || { echo "rttytx: the key-up no longer starts the RTTY modulator"; exit 1; }
	mkdir -p build/rttytx && for h in $$(sed -n 's/^#include "\(.*\)".*/\1/p' $(RTTYT_SRC) $(RTTYT_SRC:.c=.h)); do case $$h in rtty.h|textrx.h) ;; *) : > build/rttytx/$$h;; esac; done
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-sign-compare -Wno-comment -Wno-unused-parameter -Wno-missing-field-initializers -Wno-old-style-declaration -Ibuild/rttytx -I$(dir $(RTTYT_SRC)) -DRTTY_SRC='"$(abspath $(RTTYT_SRC))"' test/test_rttytx.c decrx/rttyrx.c decrx/cwrx.c -lm -o $@

# cw-key-memory: what is keyed while TX comes up goes out late, not lost: cw_gen.c whole, over empty headers, with
# radio_management.c's requests and HandlePttOnOff and the key lines' glue cut out of the fork's text (test_cwkeep.c)
CWK_D = $(dir $(RM_SRC))..
CWK_T = $(if $(wildcard $(RM_SRC)),build/test_cwkeep)
CWK_H = uhsdr_board.h radio_management.h softdds.h cat_driver.h ui_driver.h uhsdr_digi_buffer.h pmr171_cwtext_glue.h pmr171_txrefuse_glue.h pmr171_vox_glue.h pmr171_pttpin_glue.h arm_math.h
test: run-cwkeep
.PHONY: run-cwkeep
run-cwkeep: $(CWK_T)
	$(if $(CWK_T),timeout 600 ./build/test_cwkeep,@echo "cwkeep: skipped, no $(RM_SRC)")
build/test_cwkeep: test/test_cwkeep.c $(RM_SRC) $(CWK_D)/audio/cw/cw_gen.c $(CWK_D)/audio/cw/cw_gen.h $(CWK_D)/audio/audio_driver.c $(CWK_D)/audio/tx_processor.c $(CWK_D)/pmr171/pmr171_pttpin_glue.c $(CWK_D)/pmr171/pmr171_txprotect_glue.c pttpin/pttpin.c txrefuse/txrefuse.c | build
	mkdir -p build/cwkeep && for h in $(CWK_H); do : > build/cwkeep/$$h; done && cp $(CWK_D)/audio/cw/cw_gen.c $(CWK_D)/audio/cw/cw_gen.h build/cwkeep/
	awk '/^static volatile bool kbd_tx; [/][/] below/{print} /^const int32_t ptt_debounce_time/||(!h&&/^static (bool tx_refused|volatile uint32_t tx_offs);/){print} /^(static )?(void|bool) RadioManagement_(KeyboardStop|Request_TxOn|Request_TxOnLine|Request_TxOnCat|Request_TxOnPaddle|Request_TxOff)\([^;]*$$/{p=1} /^#define PTT_BREAK_IDLE/{h=1} /^void RadioManagement_HandlePttOnOff/{h=2} p||h{print} p&&/^}/{p=0} h==2&&/^}/{h=0}' $(RM_SRC) > build/cwkeep/rm.c
	awk '/^static pttpin_panel_t panel/{p=1} p{print} /^void Pmr171PttPin_Exti/{q=1} q&&/^}/{exit}' $(CWK_D)/pmr171/pmr171_pttpin_glue.c > build/cwkeep/pin.c
	@test "$$(grep -c 'CwGen_KeysKept' build/cwkeep/rm.c)" = 2 && test "$$(grep -c 'CwGen_KeyAsked' build/cwkeep/pin.c)" = 1 || { echo "cwkeep: the key-up's text not found"; exit 1; }
	@test "$$(grep -A2 'if (txrx_mode_final == TRX_MODE_RX)' $(RM_SRC) | grep -c 'CwGen_TxEnds();')" = 1 || { echo "cwkeep: the switch to receive no longer tells the keyer"; exit 1; }
	@test "$$(grep -c 'CwGen_Keep(adb.iq_buf' $(CWK_D)/audio/audio_driver.c)" = 1 && test "$$(grep -c 'CwGen_Keep(adb.iq_buf' $(CWK_D)/audio/tx_processor.c)" = 1 \
	  && test "$$(grep -c 'signal_active = CwGen_ProcessTx(' $(CWK_D)/audio/tx_processor.c)" = 1 && test "$$(grep -c 'CwGen_DropKept();' $(CWK_D)/pmr171/pmr171_txprotect_glue.c)" = 1 \
	  || { echo "cwkeep: the audio interrupt or the trip no longer calls the keyer as the test does"; exit 1; }
	$(CC) $(CFLAGS) -Wno-sign-compare -Wno-unused-parameter -Wno-old-style-declaration -DPMR171_BOARD -DPMR171_CAT -Ibuild/cwkeep -DCW_SRC='"$(abspath build/cwkeep/cw_gen.c)"' \
	  -DKEEP_RM='"$(abspath build/cwkeep/rm.c)"' -DKEEP_PIN='"$(abspath build/cwkeep/pin.c)"' test/test_cwkeep.c pttpin/pttpin.c txrefuse/txrefuse.c -lm -o $@

# fix-104-1: the key-up's wait for the tuner's relays (RadioManagement_TunerHoldsKeyUp) and the PTT request it
# keeps (RadioManagement_HandlePttOnOff), cut out of radio_management.c's text and run over stubs
PTTW_T = $(if $(wildcard $(RM_SRC)),build/test_pttwait build/test_vumode_pre)
test: run-pttwait
run-pttwait: $(PTTW_T)
	$(if $(PTTW_T),timeout 300 ./build/test_pttwait,@echo "pttwait: skipped, no $(RM_SRC)")
	$(if $(PTTW_T),timeout 300 ./build/test_vumode_pre,@echo "vumode pre: skipped, no $(RM_SRC)")
# fix-333-7 (review 4 L4): the link's and Bluetooth's TX pre-checks, cut from their glue, refuse V/UHF off FM as the chain does
build/test_vumode_pre: test/test_vumode_pre.c $(OPG_SRC) $(dir $(OPG_SRC))pmr171_uikeys_glue.c $(dir $(OPG_SRC))pmr171_bt_glue.c $(dir $(OPG_SRC))pmr171_swrsweep_glue.c $(KEYERG_SRC) txrefuse/txrefuse.c | build
	awk '/^static uint8_t tx_policy\(/{p=1} p{print} p&&/^}/{exit}' $(OPG_SRC) > build/vmp_link.c
	awk '/^static int tx_check\(/{p=1} p{print} p&&/^}/{exit}' $(dir $(OPG_SRC))pmr171_bt_glue.c > build/vmp_bt.c
	awk '/^uint32_t Pmr171UiKeys_KeyUpHz\(/{p=1} p{print} p&&/^}/{exit}' $(dir $(OPG_SRC))pmr171_uikeys_glue.c > build/vmp_keyup.c
	awk '/^static const char \*vu_mode_no\(/{p=1} p{print} p&&/^}/{exit}' $(dir $(OPG_SRC))pmr171_swrsweep_glue.c > build/vmp_sweep.c
	awk '/^static int env_policy\(/{print; exit}' $(KEYERG_SRC) > build/vmp_keyer.c
	@test "$$(grep -c env_policy build/vmp_keyer.c)" = 1 || { echo "vumode pre: the keyer's env_policy not found"; exit 1; }
	$(CC) $(CFLAGS) -DKEYUP='"$(abspath build/vmp_keyup.c)"' -DLINK='"$(abspath build/vmp_link.c)"' -DBT='"$(abspath build/vmp_bt.c)"' -DSWEEP='"$(abspath build/vmp_sweep.c)"' -DKEYER='"$(abspath build/vmp_keyer.c)"' -DSWEEP_FIRST=$$(awk '/^const char \*Pmr171SwrSweep_Start\(/{p=1} p&&/vu_mode_no\(/&&!v{v=NR} p&&/sws_may_start\(/&&!m{m=NR} p&&/^}/{exit} END{print (v&&m&&v<m)?1:0}' $(dir $(OPG_SRC))pmr171_swrsweep_glue.c) test/test_vumode_pre.c txrefuse/txrefuse.c -o $@
# mute-wait: the TX switch's wait for the audio interrupt's muted blocks, cut out of radio_management.c; the only
# loop on that count, so none is left without its limit
MUTW_T = $(if $(wildcard $(RM_SRC)),build/test_mutewait)
.PHONY: run-mutewait
test: run-mutewait
run-mutewait: $(MUTW_T)
	$(if $(MUTW_T),timeout 300 ./build/test_mutewait,@echo "mutewait: skipped, no $(RM_SRC)")
build/test_mutewait: test/test_mutewait.c $(RM_SRC) | build
	@test "$$(grep -c 'while *(ts.audio_dac_muting_buffer_count' $(RM_SRC))" = 1 || { echo "mutewait: a wait for the muted blocks without RadioManagement_MuteWait's limit in $(RM_SRC)"; exit 1; }
	awk '/^static bool RadioManagement_MuteWait\(/{p=1} p{print} p&&/^}/{exit}' $(RM_SRC) > build/mutewait_fn.c
	@test "$$(grep -c 'return false;' build/mutewait_fn.c)" = 1 || { echo "mutewait: RadioManagement_MuteWait not found in $(RM_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -DWAIT='"$(abspath build/mutewait_fn.c)"' test/test_mutewait.c -o $@
# audio-comes-back: the audio clock stopped in receive, UiDriver_AudioStall and the DMA's restart cut out of the fork
AUSI_SRC ?= $(dir $(UIDRV_SRC))../audio/codec/uhsdr_hw_i2s.c
AUS_T = $(if $(wildcard $(UIDRV_SRC)),build/test_audiostall)
.PHONY: run-audiostall
test: run-audiostall
run-audiostall: $(AUS_T)
	$(if $(AUS_T),timeout 300 ./build/test_audiostall,@echo "audiostall: skipped, no $(UIDRV_SRC)")
build/test_audiostall: test/test_audiostall.c uitime/audiostall.h uitime/uitime.h $(UIDRV_SRC) $(AUSI_SRC) | build
	awk '/^static void UiDriver_AudioStall\(void\)/{p=1} p{print} p&&/^}/{e=1;exit} END{exit !e}' $(UIDRV_SRC) > build/audiostall_ui.c || { echo "audiostall: UiDriver_AudioStall not found in $(UIDRV_SRC)"; exit 1; }
	awk '/^static (bool UiDriver_SupplyLow|void UiDriver_AudioSave)\(void\)/{p=1;n++} p{print} p&&/^}/{p=0} END{exit n!=2}' $(UIDRV_SRC) > build/audiostall_save.c || { echo "audiostall: UiDriver_AudioSave not found in $(UIDRV_SRC)"; exit 1; }
	@test "$$(grep -c '^[[:space:]]*UiDriver_AudioStall();' $(UIDRV_SRC))" = 1 || { echo "audiostall: not called once in $(UIDRV_SRC)"; exit 1; }
	awk '/^void UhsdrHwI2s_Codec_RestartDMA\(void\)/{p=1} p{print} p&&/^}/{e=1;exit} END{exit !e}' $(AUSI_SRC) > build/audiostall_dma.c || { echo "audiostall: UhsdrHwI2s_Codec_RestartDMA not found in $(AUSI_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -DSTALL='"$(abspath build/audiostall_ui.c)"' -DDMA='"$(abspath build/audiostall_dma.c)"' -DSAVE='"$(abspath build/audiostall_save.c)"' test/test_audiostall.c -o $@
# txrx-switch: the TX switch itself (tune-cat-stop's review, finding 2), cut out as it is built, over the whole of
# pmr171_txswitch_glue.c and its header: every pin, DAC, expander, tuner, codec and carrier step, both ways
TXRX_G ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txswitch_glue
TXRX_T = $(if $(wildcard $(RM_SRC)),build/test_txrxswitch)
.PHONY: run-txrxswitch
test: run-txrxswitch
run-txrxswitch: $(TXRX_T)
	$(if $(TXRX_T),timeout 300 ./build/test_txrxswitch,@echo "txrxswitch: skipped, no $(RM_SRC)")
build/test_txrxswitch: build/tx_source.h test/test_txrxswitch.c txcarrier/txcarrier.c txcarrier/txcarrier.h $(BK) $(SIP) $(RM_SRC) $(TXRX_G).c $(TXRX_G).h $(TXSW) $(EEC) $(TXP) txrefuse/txrefuse.c rfpath/bandfollow.h | build
	awk 'NR==FNR{print; next} /^static bool RadioManagement_MuteWait\(/||/^void RadioManagement_SwitchTxRx\(/{p=1;n++} p{print} p&&/^}/{p=0} END{exit n!=2}' build/tx_source.h $(RM_SRC) > build/txrxswitch_rm.c || { echo "txrxswitch: the TX switch not found in $(RM_SRC)"; exit 1; }
	@test "$$(grep -c 'Pmr171TxSwitch_DriveOps(txsw_ops)' $(RM_SRC)) $$(grep -rhoE --include=*.c 'Pmr171TxSwitch_DriveOps\(' $(UNKB_F)/drivers $(UNKB_F)/src $(UNKB_F)/hardware | wc -l)" = "1 2" || { echo "txrxswitch: the drive starts at a new place: it must wait TXSW_TR_WAIT_MS after the T/R pin too"; exit 1; }
	sed '/^#include/d' $(TXRX_G).h > build/txrxswitch_glue.h
	sed '/^#include/d' $(TXRX_G).c > build/txrxswitch_glue.c
	$(CC) $(CFLAGS) -DSWITCH='"$(abspath build/txrxswitch_rm.c)"' -DGLUEH='"$(abspath build/txrxswitch_glue.h)"' -DGLUE='"$(abspath build/txrxswitch_glue.c)"' -Itxcarrier test/test_txrxswitch.c txcarrier/txcarrier.c $(BK) $(SIP) $(TXSW) $(EEC) softi2c/softi2c.c $(TXP) txrefuse/txrefuse.c -o $@ -lm
# bias-offset: the bias rule with the table as the firmware has it and with something in it; the whole key-up with the
# bench image's developer row; that row in the settings table of that image, and its words in no other
.PHONY: run-biasoff
test: run-biasoff
run-biasoff: build/test_biasoff build/test_biasoff_set build/test_biasrow $(if $(TXRX_T),build/test_txrxswitch_dev)
	timeout 300 ./build/test_biasoff
	timeout 300 ./build/test_biasoff_set
	timeout 300 ./build/test_biasrow
	@! grep -n -e wattstab -e wattset -e pwrtab txprotect/txprotect.c txprotect/txprotect.h || { echo "biasoff: watt protection reads a watts table: more bias gives more than the table says"; exit 1; }
	@! grep -qa -e "10 and 17 m bias" -e "DEV BIAS" build/test_settings build/test_txrxswitch 2>/dev/null || { echo "biasoff: the developer row in a build without its flag"; exit 1; }
	$(if $(TXRX_T),timeout 300 ./build/test_txrxswitch_dev,@echo "biasoff: the key-up skipped, no $(RM_SRC)")
build/test_biasoff: $(TXSW) txswitch/txswitch.h $(EEC) softi2c/softi2c.c test/test_biasoff.c | build
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@
build/test_biasoff_set: $(TXSW) txswitch/txswitch.h $(EEC) softi2c/softi2c.c test/test_biasoff.c | build
	$(CC) $(CFLAGS) -DPMR171_BIAS_PCT_17M=30u -DPMR171_BIAS_PCT_10M=100u $(filter %.c,$^) -o $@
build/test_biasrow: settings/settings.c settings/settings.h $(UIM) uikeys/uikeys.c test/test_biasrow.c | build
	$(CC) $(CFLAGS) -DPMR171_DEV_BIAS $(filter %.c,$^) -o $@
build/test_txrxswitch_dev: build/test_txrxswitch
	$(CC) $(CFLAGS) -DPMR171_DEV_BIAS -DSWITCH='"$(abspath build/txrxswitch_rm.c)"' -DGLUEH='"$(abspath build/txrxswitch_glue.h)"' -DGLUE='"$(abspath build/txrxswitch_glue.c)"' -Itxcarrier test/test_txrxswitch.c txcarrier/txcarrier.c $(BK) $(SIP) $(TXSW) $(EEC) softi2c/softi2c.c $(TXP) txrefuse/txrefuse.c -o $@ -lm
# unknown-board (test row A9): the board check forced to unknown and real unknown boards, every TX source through the
# requests, the tune and the TX switch as built, over the real policy glue. UNKB_SRC: every file that asks for TX and how;
# the two counts: only the PTT handler and the tune switch to TX, only Request_TxOn sets the PTT request.
UNKB_T = $(if $(wildcard $(RM_SRC)),build/test_unknown_board)
UNKB_F = ../uhsdr/mchf-eclipse
.PHONY: run-unknown-board
test: run-unknown-board
run-unknown-board: $(UNKB_T)
	$(if $(UNKB_T),timeout 300 ./build/test_unknown_board,@echo "unknown board: skipped, no $(RM_SRC)")
build/test_unknown_board: build/tx_source.h test/test_unknown_board.c txcarrier/txcarrier.c txcarrier/txcarrier.h $(BK) $(SIP) test/unkboard_policy.c test/unkboard_forced.c test/unkboard.h test/test_txrxswitch.c $(wildcard test/txpglue_stub/*.h) $(RM_SRC) $(TXPG_SRC) $(TXRX_G).c $(TXRX_G).h $(TXSW) $(EEC) $(EXP) $(RFP) $(BRD) rfpath/rfp_relays.c $(TXP) pttpin/pttpin.c txrefuse/txrefuse.c rfpath/bandfollow.h FORCE_UNKB $(SPL) | build
	awk 'NR==FNR{print; next} /^static bool RadioManagement_MuteWait\(/||/^void RadioManagement_SwitchTxRx\(/{p=1;n++} p{print} p&&/^}/{p=0} END{exit n!=2}' build/tx_source.h $(RM_SRC) > build/unkboard_rm.c
	awk '/^static (bool tx_refused|volatile uint32_t tx_offs);/{print} /^(void|bool) RadioManagement_(Request_(TxOn|TxOnLine|TxOnCat|TxOnPaddle|TxOnVox|TxOnKeyboard)|Tune)\([^;]*$$/{p=1;n++} p{print} p&&/^}/{p=0} END{exit n!=7}' $(RM_SRC) > build/unkboard_ask.c
	@test "$$(grep -rhoE --include=*.c 'SwitchTxRx\(TRX_MODE_TX' $(UNKB_F)/drivers $(UNKB_F)/src $(UNKB_F)/hardware | wc -l) $$(grep -cE 'SwitchTxRx\(TRX_MODE_TX' $(RM_SRC))" = "2 2" || { echo "unknown board: a new caller switches to TX: add it to the test"; exit 1; }
	@test "$$(grep -rhoE --include=*.c --include=*.h 'ts\.ptt_req *= *(true|1)' $(UNKB_F)/drivers $(UNKB_F)/src $(UNKB_F)/hardware | wc -l) $$(grep -cE 'ts\.ptt_req *= *(true|1)' $(RM_SRC))" = "2 2" || { echo "unknown board: a new writer of the PTT request: add it to the test"; exit 1; }
	grep -rnoE --include=*.c 'RadioManagement_Request_TxOn[A-Za-z]*' $(UNKB_F)/drivers $(UNKB_F)/src | grep -v '/radio_management\.c:' | sed -E 's|^.*/([^/:]+):[0-9]+:(.*)$$|SRC("\1", \2)|' | sort -u > build/unkboard_src.h
	sed '/^#include/d' $(TXRX_G).h > build/unkboard_glue.h
	sed '/^#include/d' $(TXRX_G).c > build/unkboard_glue.c
	cp $(TXPG_SRC) build/unkboard_policy_src.c
	$(CC) $(CFLAGS) -Itest/txpglue_stub -I$(dir $(TXPG_SRC)) -DGLUE_SRC='"$(abspath build/unkboard_policy_src.c)"' -c test/unkboard_policy.c -o build/unkboard_policy.o
	$(CC) $(CFLAGS) -Itest -Ipttpin -DTXRX_POLICY -DSWITCH='"$(abspath build/unkboard_rm.c)"' -DASK='"$(abspath build/unkboard_ask.c)"' -DSOURCES='"$(abspath build/unkboard_src.h)"' -DGLUEH='"$(abspath build/unkboard_glue.h)"' -DGLUE='"$(abspath build/unkboard_glue.c)"' -Itxcarrier test/test_unknown_board.c txcarrier/txcarrier.c $(BK) $(SIP) build/unkboard_policy.o test/unkboard_forced.c $(TXSW) $(EEC) $(EXP) $(RFP) $(BRD) rfpath/rfp_relays.c $(TXP) pttpin/pttpin.c txrefuse/txrefuse.c -o $@ -lm $(SPL)
.PHONY: FORCE_UNKB
FORCE_UNKB:
# ptt-stops-send: the operator's PTT ends every automatic send (pmr171_pttstop_glue.c), with the wired PTT's glue and the PTT handler's gate
.PHONY: run-pttstop
run-pttstop: $(PTTS_T)
	$(if $(PTTS_T),timeout 300 ./build/test_pttstop_glue,@echo "pttstop: skipped, no $(PTTS_SRC)")
# fix-363-2: the PTT handler and the PTT's stop, for test/pttkey.h in each sender's own test
KEYUP    = build/pttkey_handler.c build/pttkey_stop.c
KEYUP_D  = -DKY_HANDLER='"$(abspath build/pttkey_handler.c)"' -DKY_STOP='"$(abspath build/pttkey_stop.c)"'
build/pttkey_handler.c: $(RM_SRC) | build
	awk '/^static volatile uint32_t tx_offs;/{print} /^#define PTT_BREAK_IDLE/{p=1} p{print} /^void RadioManagement_HandlePttOnOff/{h=1} h&&/^}/{exit}' $(RM_SRC) > $@
	@grep -q 'SwitchTxRx(TRX_MODE_RX,false)' $@ || { echo "pttkey: the PTT handler not found in $(RM_SRC)"; rm -f $@; exit 1; }
build/pttkey_stop.c: $(PTTS_SRC) | build
	sed '/^#include/d' $(PTTS_SRC) > $@
run-pttstop: run-pttkey
.PHONY: run-pttkey
run-pttkey: $(if $(PTTS_T),build/test_pttkey)
	$(if $(PTTS_T),timeout 300 ./build/test_pttkey,@echo "pttkey: skipped, no $(PTTS_SRC)")
build/test_pttkey: test/test_pttkey.c test/pttkey.h sstv/sstv_send.h $(KEYUP) | build
	$(CC) $(CFLAGS) -Isstv -Ioproto -Ipttpin -I$(dir $(PTTS_SRC)) $(KEYUP_D) test/test_pttkey.c -o $@
# fix-368-2: the first CW over after a stop is whole: the real cw_gen.c, its text and the stop together
CWSTOP_CW ?= $(dir $(RM_SRC))../audio/cw/cw_gen.c
CWSTOP_DIGI ?= $(dir $(CWSTOP_CW))uhsdr_digi_buffer.c
CWSTOP_TXT = $(dir $(PTTS_SRC))pmr171_cwtext_glue.c
CWSTOP_T = $(if $(wildcard $(CWSTOP_CW)),build/test_cwstop)
run-pttstop: run-cwstop
.PHONY: run-cwstop
run-cwstop: $(CWSTOP_T)
	$(if $(CWSTOP_T),timeout 300 ./build/test_cwstop,@echo "cwstop: skipped, no $(CWSTOP_CW)")
build/test_cwstop: test/test_cwstop.c $(wildcard test/cwstop_stub/*.h) $(CWSTOP_CW) $(CWSTOP_DIGI) $(CWSTOP_TXT) $(KEYUP) cwtext/cwtext.c pttpin/pttpin.c | build
	cp $(CWSTOP_CW) build/cwstop_cwgen.c
	cp $(CWSTOP_DIGI) build/cwstop_digi.c
	cp $(CWSTOP_TXT) build/cwstop_cwtext.c
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-sign-compare -Wno-comment -Wno-unused-parameter -Itest/cwstop_stub -Ioproto -Icwtext -Itxpolicy -Ipttpin -Ikeyer -Iinclude $(KEYUP_D) -DCS_CWGEN='"$(abspath build/cwstop_cwgen.c)"' -DCS_DIGI='"$(abspath build/cwstop_digi.c)"' -DCS_CWTEXT='"$(abspath build/cwstop_cwtext.c)"' $(if $(shell grep -l CwGen_KeyAsked $(CWSTOP_CW)),-DCS_KEEP) $(CWSTOP_X) test/test_cwstop.c cwtext/cwtext.c -lm -o $@
# fix-368-3: the end of an RTTY or PSK over and the PTT over a carrier, with the real modulators too
PTTO_PSK ?= $(dir $(RM_SRC))../audio/psk.c
PTTO_T = $(if $(wildcard $(PTTO_PSK)),build/test_pttover)
run-pttstop: run-pttover
.PHONY: run-pttover
run-pttover: $(PTTO_T)
	$(if $(PTTO_T),timeout 900 ./build/test_pttover,@echo "pttover: skipped, no $(PTTO_PSK)")
# the keyboard's rows ask the real TX lock and TX timer
PTTO_G = test/pttover_guard.c $(TXP) $(BRD) $(TXPR) $(MTR) $(EXP) $(EEC)
build/test_pttover: $(PTTO_G) test/test_pttover.c $(dir $(PTTS_SRC))pmr171_pttpin_glue.c $(wildcard test/cwstop_stub/*.h test/pttover_stub/*.h) $(CWSTOP_CW) $(CWSTOP_DIGI) $(CWSTOP_TXT) $(PTTO_PSK) $(dir $(PTTO_PSK))rtty.c $(dir $(PTTS_SRC))pmr171_oproto_glue.c $(dir $(PTTS_SRC))pmr171_usbkbd_glue.c keys/usbkbd.c keys/usbkbd.h $(KEYUP) cwtext/cwtext.c pttpin/pttpin.c | build
	cp $(CWSTOP_CW) build/pttover_cwgen.c
	cp $(CWSTOP_DIGI) build/pttover_digi.c
	cp $(CWSTOP_TXT) build/pttover_cwtext.c
	{ echo "#include \"uhsdr_board.h\""; echo "#include \"arm_math.h\""; cat $(PTTO_PSK); } > build/pttover_psk.c
	{ echo "#include \"arm_math.h\""; cat $(dir $(PTTO_PSK))rtty.c; } > build/pttover_rtty.c
	awk '/^static void radio\(/{p=1;next} p&&/^[{]/{next} p{print} p&&/tx_req =/{exit}' $(dir $(PTTS_SRC))pmr171_oproto_glue.c > build/pttover_radio.c
	@grep -q 'r->tx_req' build/pttover_radio.c || { echo "pttover: radio() not found in pmr171_oproto_glue.c"; exit 1; }
	awk '/^static void press[(]/{p=1} p{print} p&&/^}/{exit}' $(dir $(PTTS_SRC))pmr171_pttpin_glue.c > build/pttover_press.c
	@grep -q 'Pmr171PttStop_Press()' build/pttover_press.c || { echo "pttover: press() with its stop not found in pmr171_pttpin_glue.c"; exit 1; }
	sed '/^#include/d;/^extern USBH/d' $(dir $(PTTS_SRC))pmr171_usbkbd_glue.c > build/pttover_kbd.c
	awk '/^static volatile bool kbd_tx; [/][/] below/{print} /^(static )?void RadioManagement_(Pmr171TxRecheck|KeyboardStop|Request_TxOff|Request_TxOffCmd)[(]/{p=1} p{print} p&&/^}/{p=0}' $(RM_SRC) > build/pttover_txoff.c
	@test $$(grep -c '^void RadioManagement_\(Pmr171TxRecheck\|Request_TxOff\|Request_TxOffCmd\)(' build/pttover_txoff.c) = 3 || { echo "pttover: the TX off requests or the TX recheck not found in $(RM_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -O2 -DPMR171_BOARD -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-sign-compare -Wno-comment -Wno-unused-parameter -Wno-missing-field-initializers -Itest/cwstop_stub -Itest/pttover_stub -idirafter $(dir $(PTTO_PSK)) -Idecrx -c build/pttover_psk.c -o build/pttover_psk.o
	$(CC) $(CFLAGS) -O2 -DPMR171_BOARD -DUSE_RTTY_PROCESSOR -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-sign-compare -Wno-comment -Wno-unused-parameter -Wno-missing-field-initializers -Itest/cwstop_stub -Itest/pttover_stub -idirafter $(dir $(PTTO_PSK)) -Idecrx -c build/pttover_rtty.c -o build/pttover_rtty.o
	$(CC) $(CFLAGS) -O2 -r $(PTTO_G) -o build/pttover_guard.o
	$(CC) $(CFLAGS) -O2 -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-sign-compare -Wno-comment -Wno-unused-parameter -Itest/cwstop_stub -Itest/pttover_stub -idirafter $(dir $(PTTO_PSK)) -Ioproto -Icwtext -Itxpolicy -Ipttpin -Ikeyer -Iinclude $(KEYUP_D) -DCS_CWGEN='"$(abspath build/pttover_cwgen.c)"' -DCS_DIGI='"$(abspath build/pttover_digi.c)"' -DCS_CWTEXT='"$(abspath build/pttover_cwtext.c)"' -DPO_RADIO='"$(abspath build/pttover_radio.c)"' -DPO_PRESS='"$(abspath build/pttover_press.c)"' -DPO_KBD='"$(abspath build/pttover_kbd.c)"' -DPO_TXOFF='"$(abspath build/pttover_txoff.c)"' $(if $(shell grep -l CwGen_KeyAsked $(CWSTOP_CW)),-DCS_KEEP) $(if $(shell grep -l CwGen_PaddleTap $(CWSTOP_CW)),-DPO_NEXT) $(PTTO_X) test/test_pttover.c build/pttover_psk.o build/pttover_rtty.o build/pttover_guard.o decrx/pskrx.c decrx/cwrx.c cwtext/cwtext.c keys/usbkbd.c -lm -o $@
build/test_pttstop_glue: test/test_pttstop_glue.c $(wildcard test/pttstop_stub/*.h) $(PTTS_SRC) $(dir $(PTTS_SRC))pmr171_keys_glue.c $(dir $(PTTS_SRC))pmr171_pttpin_glue.c $(RM_SRC) $(PTTP) | build
	grep '^uint32_t Pmr171Keys_Physical(void) {' $(dir $(PTTS_SRC))pmr171_keys_glue.c > build/pttstop_phys.c
	awk '/ptt_req && Pmr171PttStop_Drops/{p=1} p{print} p&&/^        }$$/&&++n==2{exit}' $(RM_SRC) > build/pttstop_gate.c
	@grep -q 'ptt_req = false' build/pttstop_gate.c && grep -q 'tx_stop_req = true' build/pttstop_gate.c || { echo "pttstop: the PTT handler's gate not found in $(RM_SRC)"; exit 1; }
	cp $(PTTS_SRC) build/pttstop_src.c
	cp $(dir $(PTTS_SRC))pmr171_pttpin_glue.c build/pttstop_pin.c
	$(CC) $(CFLAGS) -DPMR171_CAT -Itest/pttstop_stub -I$(dir $(PTTS_SRC)) -Ipttpin -Ikeys -Ituner -Iswrsweep -DPHYS='"$(abspath build/pttstop_phys.c)"' -DGATE='"$(abspath build/pttstop_gate.c)"' test/test_pttstop_glue.c build/pttstop_src.c build/pttstop_pin.c $(filter %.c,$(PTTP)) -o $@
build/test_pttwait: test/test_pttwait.c $(RM_SRC) txrefuse/txrefuse.c | build
	awk '/^static bool RadioManagement_TunerHoldsKeyUp\(/{p=1} p{print} p&&/^}/{exit}' $(RM_SRC) > build/pttwait_gate.c
	awk '/\/\/ we are asked to start TX/{p=1} p{print} p&&/^        }$$/{exit}' $(RM_SRC) > build/pttwait_req.c
	@test "$$(grep -c Pmr171Tuner_KeyWaiting build/pttwait_req.c)" = 1 || { echo "pttwait: the request's text not found in $(RM_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -Ituner -DGATE='"$(abspath build/pttwait_gate.c)"' -DREQ='"$(abspath build/pttwait_req.c)"' test/test_pttwait.c txrefuse/txrefuse.c -o $@

# page-roll (review-366): the keys in a stop for a flash erase, over the fork's own text (test_stopkeys.c)
SK_D = $(dir $(RM_SRC))..
build/test_stopkeys: test/test_stopkeys.c $(RM_SRC) $(RM_SRC:.c=.h) $(SK_D)/pmr171/pmr171_cat_glue.c $(SK_D)/pmr171/pmr171_ft817.c $(SK_D)/pmr171/pmr171_oproto_glue.c $(SK_D)/cat/cat_driver.c opctl/opctl.c $(SK_D)/audio/cw/cw_gen.c $(SK_D)/pmr171/pmr171_pttpin_glue.c $(SK_D)/pmr171/pmr171_keys_glue.c pttpin/pttpin.c keys/keys.c txrefuse/txrefuse.c uitime/uitime.h | build
	awk '/^static volatile bool kbd_tx; [/][/] below/{print} /^const int32_t ptt_debounce_time/{print} /^(static )?(void|bool) RadioManagement_(KeyboardStop|TxStale|TxWait|Request_TxOn|Request_TxOnLine|Request_TxOnPaddle|Request_TxOnCat|Request_TxOff|Request_TxOffCmd)\([^;]*$$/{p=1} (!h&&/^static (bool tx_refused|volatile uint32_t tx_offs);/){print} /^#define PTT_BREAK_IDLE/{h=1} /^void RadioManagement_HandlePttOnOff/{h=2} p||h{print} p&&/^}/{p=0} h==2&&/^}/{h=0}' $(RM_SRC) > build/sk_rm.c
	awk '/^(void|bool) RadioManagement_Request_TxOnCat\(/{print} /^inline bool RadioManagement_IsTxDisabled\(\)/{p=1; sub(/^inline/, "static inline")} p{print} p&&/^}/{p=0}' $(RM_SRC:.c=.h) > build/sk_rmh.c
	awk '/^    if \(txrx_mode != TRX_MODE_RX && RadioManagement_FmRefuse\(\)\)/{p=1} p{print} p&&/^    }/{exit}' $(RM_SRC) > build/sk_fm.c
	awk '/^(void|bool) (Ft817Cat_TxOnCat|Ft817Cat_DropPtt)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(SK_D)/pmr171/pmr171_ft817.c > build/sk_ft.c
	awk '/^(static )?(void|bool) (CatDriver_CatEnableTX|CatDriver_CatPttActive)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(SK_D)/cat/cat_driver.c > build/sk_drv.c
	awk '/^(static void glue_set_ptt|void CatDriver_DropPtt|uhsdr_bool CatDriver_CatPttActive)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(SK_D)/pmr171/pmr171_cat_glue.c > build/sk_cat.c
	awk '/^static void run\(uint8_t tx\)$$/{p=1} p{print} p&&/^}/{exit}' $(SK_D)/pmr171/pmr171_oproto_glue.c >> build/sk_cat.c
	@test "$$(cat build/sk_rmh.c build/sk_fm.c build/sk_ft.c build/sk_drv.c build/sk_cat.c | grep -c '^}\|^    }$$')" -ge 9 || { echo "stop keys: CAT's text not found"; exit 1; }
	mkdir -p build/stopkeys && for h in $(CWK_H); do : > build/stopkeys/$$h; done && cp $(SK_D)/audio/cw/cw_gen.c $(SK_D)/audio/cw/cw_gen.h build/stopkeys/   # whole, as test_cwkeep
	awk '/^static pttpin_panel_t panel/{p=1} p{print} /^void Pmr171PttPin_Exti/{q=1} q&&/^}/{exit}' $(SK_D)/pmr171/pmr171_pttpin_glue.c > build/sk_pin.c
	awk '/^static uint8_t km_knob_wait/{p=1} /^uint32_t Pmr171Keys_Scan/{exit} p{print}' $(SK_D)/pmr171/pmr171_keys_glue.c > build/sk_keys.c
	awk '/^uint32_t Pmr171Keys_EncoderCount/{p=1} p{print} p&&/^}/{exit}' $(SK_D)/pmr171/pmr171_keys_glue.c > build/sk_enc.c
	$(CC) $(CFLAGS) -Wno-sign-compare -DPMR171_BOARD -DPMR171_CAT -Ipttpin -Itxrefuse -Iuitime -Ikeys -DSK_RM_C='"$(abspath build/sk_rm.c)"' -Wno-unused-parameter -Ibuild/stopkeys -DSK_CW_C='"$(abspath build/stopkeys/cw_gen.c)"' \
	  -DSK_PIN_C='"$(abspath build/sk_pin.c)"' -DSK_KEYS_C='"$(abspath build/sk_keys.c)"' -DSK_ENC_C='"$(abspath build/sk_enc.c)"' \
	  -DSK_RMH_C='"$(abspath build/sk_rmh.c)"' -DSK_FM_C='"$(abspath build/sk_fm.c)"' -DSK_FT_C='"$(abspath build/sk_ft.c)"' -DSK_DRV_C='"$(abspath build/sk_drv.c)"' -DSK_CAT_C='"$(abspath build/sk_cat.c)"' \
	  test/test_stopkeys.c pttpin/pttpin.c keys/keys.c txrefuse/txrefuse.c opctl/opctl.c -lm -o $@

# cat-ptt-refused: a refused key-up leaves no PTT held: CAT's two drivers and the RTS PTT (cat_driver.c, pmr171_cat_glue.c,
# pmr171_ft817.c), the requests and the PTT handler (radio_management.c), cut out of the fork's text, as written
PTTR_T = $(if $(and $(wildcard $(RM_SRC)),$(wildcard $(CATG_SRC))),build/test_pttrefuse)
test: run-pttrefuse
.PHONY: run-pttrefuse
run-pttrefuse: $(PTTR_T)
	$(if $(PTTR_T),timeout 300 ./build/test_pttrefuse,@echo "pttrefuse: skipped, no $(RM_SRC)")
build/test_pttrefuse: test/test_pttrefuse.c $(RM_SRC) $(CATG_SRC) $(FT817_SRC) $(CATDRV_SRC) pttpin/pttpin.c txrefuse/txrefuse.c | build
	awk '/^static volatile bool kbd_tx; [/][/] below/{print} /^const int32_t ptt_debounce_time/||(!h&&/^static (bool tx_refused|volatile uint32_t tx_offs);/){print} /^(static )?(void|bool) RadioManagement_(KeyboardStop|Request_(TxOn|TxOnLine|TxOnCat|TxOnPaddle|TxOff|TxOffCmd))\([^;]*$$/{p=1} /^#define PTT_BREAK_IDLE/{h=1} /^void RadioManagement_HandlePttOnOff/{h=2} p||h{print} p&&/^}/{p=0} h==2&&/^}/{h=0}' $(RM_SRC) > build/pttrefuse_rm.c
	sed -n 's/^\(\(void\|bool\) RadioManagement_[A-Za-z_]*([^;]*)\)$$/\1;/;s/();$$/(void);/;/^[a-z]* RadioManagement_.*;$$/p' build/pttrefuse_rm.c > build/pttrefuse_rm.h
	awk '/^(static )?(void|bool) (CatDriver_CatEnableTX|CatDriver_PttOnCommand|CatDriver_CatPttActive|CatDriver_PTTKeyChangedState)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(CATDRV_SRC) > build/pttrefuse_drv.c
	{ echo "static void rts_poll(void) {"; awk '/handle emulated serial PTT Pin/{p=1} p&&/^#endif/{exit} p{print}' $(CATDRV_SRC); echo "}"; } >> build/pttrefuse_drv.c
	{ echo "static void ft817_cmd(uint8_t cmd, uint8_t *resp) { int bc = 0; switch (cmd) {"; awk '/^        case FT817_(PTT_ON|PTT_OFF|READ_TX_STATE|PTT_STATE):/{p=1} /^        case FT817_(PWR_ON|A7|READ_RX_STATE|NOOP):/{p=0} p{print}' $(CATDRV_SRC); echo "} (void)bc; }"; } >> build/pttrefuse_drv.c
	awk '/^void Ft817Cat_DropPtt\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(FT817_SRC) > build/pttrefuse_glue.c
	awk '/^(static )?(void|uhsdr_bool) (glue_set_ptt|CatDriver_CatPttActive|CatDriver_DropPtt)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(CATG_SRC) >> build/pttrefuse_glue.c
	@test "$$(cat build/pttrefuse_rm.c build/pttrefuse_drv.c build/pttrefuse_glue.c | grep -cE '^(static )?(void|bool|uhsdr_bool) (RadioManagement_HandlePttOnOff|RadioManagement_Request_TxOnCat|CatDriver_CatEnableTX|glue_set_ptt|CatDriver_DropPtt|Ft817Cat_DropPtt|CatDriver_PTTKeyChangedState)\(')" = 7 || { echo "pttrefuse: a function's text not found"; exit 1; }
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -DPR_RM='"$(abspath build/pttrefuse_rm.c)"' -DPR_RMH='"$(abspath build/pttrefuse_rm.h)"' -DPR_DRV='"$(abspath build/pttrefuse_drv.c)"' -DPR_GLUE='"$(abspath build/pttrefuse_glue.c)"' $(if $(shell grep -l Pmr171PttStop_ProgramWaits $(RM_SRC) 2>/dev/null),-DPR_NEXT) test/test_pttrefuse.c pttpin/pttpin.c txrefuse/txrefuse.c -o $@ -lm

# image-sum: the sum over the whole firmware image, and the fork's glue that reads it
IMGSUM_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_imgsum_glue.c
IMGSUM_T = $(if $(wildcard $(IMGSUM_SRC)),build/test_imgsum)
test: run-imgsum
.PHONY: run-imgsum
run-imgsum: $(IMGSUM_T)
	$(if $(IMGSUM_T),timeout 300 ./build/test_imgsum,@echo "imgsum: skipped, no $(IMGSUM_SRC)")
build/test_imgsum: test/test_imgsum.c test/imgsum_stub/uhsdr_board.h imgsum/imgsum.c imgsum/imgsum.h $(IMGSUM_SRC) $(IMGSUM_SRC:.c=.h) | build
	cp $(IMGSUM_SRC) build/imgsum_src.c
	$(CC) $(CFLAGS) -Itest/imgsum_stub -Iimgsum -I$(dir $(IMGSUM_SRC)) -DGLUE_SRC='"$(abspath build/imgsum_src.c)"' test/test_imgsum.c imgsum/imgsum.c -o $@

build/test_txrefuse: txrefuse/txrefuse.c test/test_txrefuse.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_swrsweep: $(SWS) $(TXP) $(MTR) $(UIK) $(KEY) $(BRD) rxpanel/rxpanel.c rxpanel/cwpanel.c txrefuse/txrefuse.c test/test_swrsweep.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm

# sweep-fix-4: the VSWR page's chart, cut from the UI glue, over the real engine and marker keys
SWRCH_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c
build/test_swrchart: test/test_swrchart.c test/glue_cut.awk $(SWRCH_SRC) $(SWS) $(TXP) $(BRD) $(UIA) $(UIK) $(KEY) rxpanel/rxpanel.c rxpanel/cwpanel.c | build
	awk -f test/glue_cut.awk -v re='^static (void swr_(band|x100|hz|graph)[(]|int swr_(mk_x|at_end|yh?[(])|const sws_t [*]swr_run[(])' $(SWRCH_SRC) > build/swrchart_fns.c
	$(CC) $(CFLAGS) -DCHART='"$(abspath build/swrchart_fns.c)"' test/test_swrchart.c $(SWS) $(TXP) $(BRD) $(UIA) $(UIK) $(KEY) rxpanel/rxpanel.c rxpanel/cwpanel.c -o $@ -lm

build/test_sweepcalc: $(SWC) test/test_sweepcalc.c | build
	$(CC) $(CFLAGS) -Isweepcalc $^ -o $@ -lm

build/test_menuwalk: menuwalk/menuwalk.c settings/settings.c $(UIM) uikeys/uikeys.c test/test_menuwalk.c | build
	$(CC) $(CFLAGS) -Imenuwalk -o $@ $^

# ft817-ee-guard: UHSDR's FT-817 EEPROM read and write cases, cut from cat_driver.c, in the PMR-171 image, the boot
# test image and UHSDR's own build
build/ft817ee_cases.c: $(CATDRV_SRC) | build
	awk '/case FT817_EEPROM_READ:/{p=1} /case FT817_READ_TX_STATE:/{exit} p' $(CATDRV_SRC) > $@
build/test_ft817ee: test/test_ft817ee.c build/ft817ee_cases.c | build
	$(CC) $(CFLAGS) -DPMR171_BOARD -DPMR171_CAT -DFT817EE='"$(abspath build/ft817ee_cases.c)"' test/test_ft817ee.c -o $@
build/test_ft817ee_boot: test/test_ft817ee.c build/ft817ee_cases.c | build
	$(CC) $(CFLAGS) -DPMR171_BOARD -DFT817EE='"$(abspath build/ft817ee_cases.c)"' test/test_ft817ee.c -o $@
build/test_ft817ee_uhsdr: test/test_ft817ee.c build/ft817ee_cases.c | build
	$(CC) $(CFLAGS) -DFT817EE='"$(abspath build/ft817ee_cases.c)"' test/test_ft817ee.c -o $@

build/test_fwupdate: fwupdate/fwupdate.c test/test_fwupdate.c | build
	$(CC) $(CFLAGS) -o $@ fwupdate/fwupdate.c test/test_fwupdate.c

# PEEK, with the flag a development build has; the link's own test (test_oproto) is built without it, as a release
build/test_relaytry: devpeek/relaytry.c devpeek/relaytry.h $(ATU) tuner/tuner.h oproto/oproto.c oproto/oproto.h test/test_relaytry.c | build
	$(CC) $(CFLAGS) -DPMR171_DEV_PEEK -Idevpeek -Ituner -Iinclude -o $@ devpeek/relaytry.c $(ATU) oproto/oproto.c test/test_relaytry.c -lm
build/test_devpeek: devpeek/devpeek.c devpeek/devpeek.h oproto/oproto.c oproto/oproto.h test/test_devpeek.c | build
	$(CC) $(CFLAGS) -DPMR171_DEV_PEEK -Idevpeek -Iinclude -o $@ devpeek/devpeek.c oproto/oproto.c test/test_devpeek.c
# where the probe's screen hold and SCREEN_GET meet in a development image: ui_lcd_hy28.c's own lines
SCRJ_SRC = ../uhsdr/mchf-eclipse/drivers/ui/lcd/ui_lcd_hy28.c
SCRJ_GLUE = ../uhsdr/mchf-eclipse/drivers/pmr171
.PHONY: run-scrjoint
test: run-scrjoint
run-scrjoint: build/test_scrjoint
	./build/test_scrjoint
build/test_scrjoint: $(SCRJ_SRC) $(SCRJ_GLUE)/pmr171_devpeek_glue.h devpeek/scrread.c scrhold/scrhold.c test/test_scrjoint.c | build
	awk '/^#define PMR171_PANEL_KEPT/{d=1} /^static void UiLcdHy28_OpenBulkWrite\(/{d=0; f=1} /^uint8_t UiLcdHy28_Pmr171_ScreenRead\(/{f=1} d&&!/^#endif/{print} f{print} f&&/^}/{f=0}' $(SCRJ_SRC) > build/scrjoint_src.c
	$(CC) $(CFLAGS) -DPMR171_DEV_PEEK -Idevpeek -Iscrhold -I$(SCRJ_GLUE) -DSCRJ_SRC='"$(abspath build/scrjoint_src.c)"' -o $@ devpeek/scrread.c scrhold/scrhold.c test/test_scrjoint.c
build/test_scrread: devpeek/scrread.c devpeek/scrread.h oproto/oproto.c oproto/oproto.h test/test_scrread.c | build
	$(CC) $(CFLAGS) -DPMR171_DEV_PEEK -Idevpeek -Iinclude -o $@ devpeek/scrread.c oproto/oproto.c test/test_scrread.c
build/test_diaglink: fwupdate/diaglink.c fwupdate/diaglink.h fwwriter/fwwriter.c oproto/oproto.h test/test_diaglink.c | build
	$(CC) $(CFLAGS) -Ifwwriter -Iinclude -o $@ fwupdate/diaglink.c fwwriter/fwwriter.c test/test_diaglink.c

build/test_serupd: fwupdate/serupd.c fwupdate/fwupdate.c fwwriter/fwwriter.c rfpath/rfp_board.c $(EEC) softi2c/softi2c.c test/test_serupd.c | build
	$(CC) $(CFLAGS) -Ifwwriter -o $@ fwupdate/serupd.c fwupdate/fwupdate.c fwwriter/fwwriter.c rfpath/rfp_board.c $(EEC) softi2c/softi2c.c test/test_serupd.c

# the serial update's glue and the save it runs, on stubs; its own line here keeps the test list above as it was
FWUG_SRC ?= $(dir $(OPG_SRC))pmr171_fwupdate_glue.c
FWUG_UI ?= $(dir $(OPG_SRC))../ui/ui_driver.c
FWUG_T = $(if $(wildcard $(FWUG_SRC)),build/test_fwupdate_glue)
test: $(FWUG_T)
build/test_fwupdate_glue: test/test_fwupdate_glue.c $(FWUG_SRC) $(FWUG_UI) $(OPG_SRC) $(dir $(OPG_SRC))pmr171_uikeys_glue.c opctl/opctl.h fwupdate/serupd.c fwupdate/fwupdate.c fwwriter/fwwriter.c rfpath/rfp_board.c | build
	sed -e '/^#include "/d' -e '/^int Pmr171Update_Moment(/,/^}/d' $(FWUG_SRC) > build/fwupdate_glue.c   # Moment, the autosave's look, is not this test's
	awk '/^bool UiDriver_SaveForRestart\(/{p=1} p{print} p&&/^}/{exit}' $(FWUG_UI) > build/fwupdate_save.c
	awk '/pmr171_knobdiag.acted\+\+/{p=1;next} p{print} p&&/^            continue;.*the firmware update.s confirm/{exit}' $(dir $(OPG_SRC))pmr171_uikeys_glue.c > build/fwupdate_key.c
	@grep -q 'Pmr171Update_Key(k, l, a)' build/fwupdate_key.c || { echo "fwupdate glue: the key queue's lines not found"; exit 1; }
	awk '/^    case OP_UPDATE_BEGIN:/{p=1} p{print} p&&/^    }$$/{exit}' $(OPG_SRC) > build/fwupdate_begin.c
	@grep -q 'Pmr171Update_SerialBegin' build/fwupdate_begin.c || { echo "fwupdate glue: UPDATE_BEGIN's case not found"; exit 1; }
	@awk '/^static void port_closed\(/{p=1} p{print} p&&/^}/{exit}' $(OPG_SRC) | grep -q 'Pmr171Update_LinkGone(' || { echo "fwupdate glue: a closed port must take its question with it"; exit 1; }
	$(CC) $(CFLAGS) -Ifwwriter -DGLUE='"$(abspath build/fwupdate_glue.c)"' -DUISAVE='"$(abspath build/fwupdate_save.c)"' -DKEYCASE='"$(abspath build/fwupdate_key.c)"' -DBEGINCASE='"$(abspath build/fwupdate_begin.c)"' -o $@ test/test_fwupdate_glue.c fwupdate/serupd.c fwupdate/fwupdate.c fwwriter/fwwriter.c rfpath/rfp_board.c

build/test_opiq: $(OPR) oproto/oproto.h oproto/opiq.c oproto/opiq.h test/test_opiq.c | build
	$(CC) $(CFLAGS) $(OPR) oproto/opiq.c test/test_opiq.c -o $@ -lm
build/test_oproto: $(OPR) oproto/oproto.h oproto/oprxaudio.c oproto/oprxaudio.h test/test_oproto.c oproto/vectors.json | build
	$(CC) $(CFLAGS) -DVECTORS='"$(abspath oproto/vectors.json)"' $(OPR) oproto/oprxaudio.c test/test_oproto.c -o $@
build/test_dmr: $(DMRP) test/test_dmr.c | build
	$(CC) $(CFLAGS) $^ -o $@
# txr8-lows L2: the Bluetooth glue's in_tx line, cut from its source, is tested with the mic
BTG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_bt_glue.c
build/test_btmod: $(BTM) $(KPT) $(TXPR) $(MTR) $(EXP) $(EEC) test/test_btmod.c $(wildcard $(BTG_SRC)) | build
	@# txr8-fix-lows L2-a: the glue's in_tx cases are part of the test; a glue file moved, or an in_tx
	@# line changed, fails the build instead of dropping them (the cut line is included by the test, and a
	@# second make has it as a prerequisite from the dependency file: it is never compiled by itself)
	@grep '^static int in_tx.void' $(BTG_SRC) > build/btmod_intx.c 2>/dev/null; test "$$(wc -l < build/btmod_intx.c)" = 1 || { echo "test_btmod: FAIL, no single in_tx line cut from $(BTG_SRC) (glue moved or changed)" >&2; rm -f build/btmod_intx.c; exit 1; }
	$(CC) $(CFLAGS) -DBTG_INTX='"$(abspath build/btmod_intx.c)"' $(filter-out $(BTG_SRC) %/btmod_intx.c,$^) -o $@ -lm
build/test_btmod_rx: $(BTM) $(KPT) test/test_btmod.c | build
	$(CC) $(CFLAGS) -DPMR171_RX_ONLY $^ -o $@

# bt-cat-ask: CAT from Bluetooth through btmod, the glue's own hand-over and allow, and the real dispatcher
build/test_btcat: test/test_btcat.c test/glue_cut.awk $(BTM) $(CORE) $(KPT) $(OPR) $(BTG_SRC) $(dir $(BTG_SRC))pmr171_cat_glue.c $(dir $(BTG_SRC))pmr171_oproto_glue.c | build
	awk -f test/glue_cut.awk -v re='^(static uint8_t kiss_feeding;|(static int feed_(cat|kiss|oproto)|int Pmr171Bt_(Allowed|KissHeld)|static void (allow_poll|line_check)|void (Pmr171Bt_Poll|USART1_IRQHandler))[(])' $(BTG_SRC) > build/btcat_cut.c
	awk -f test/glue_cut.awk -v re='^int Pmr171Cat_BtFeed[(]' $(dir $(BTG_SRC))pmr171_cat_glue.c >> build/btcat_cut.c
	awk -f test/glue_cut.awk -v re='^(static void (kiss_(rx|access)|panel_draw|bt_pass)|int Pmr171Oproto_Bt(Kiss|Feed)|void Pmr171Oproto_Bt(Closed|KissDrop))[(]' $(dir $(BTG_SRC))pmr171_oproto_glue.c >> build/btcat_cut.c
	grep -E '^    [.](bt_allowed|tune_busy) ' $(dir $(BTG_SRC))pmr171_cat_glue.c > build/btcat_ops.c
	$(CC) $(CFLAGS) -DBTCAT_CUT='"$(abspath build/btcat_cut.c)"' -DBTCAT_OPS='"$(abspath build/btcat_ops.c)"' test/test_btcat.c $(BTM) $(CORE) $(KPT) $(OPR) -o $@

build/test_rtsrule: $(RTSR) $(TXP) $(BRD) $(TXPR) $(MTR) test/test_rtsrule.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm
build/test_cwprac: $(CWPR) test/test_cwprac.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_mainview: $(MV) test/test_mainview.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_wfrows: $(MV) test/test_wfrows.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_uikeys: $(UIK) $(KEY) $(TXP) $(BRD) rxpanel/rxpanel.c rxpanel/cwpanel.c test/test_uikeys.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_uikeys_rxonly: $(UIK) $(KEY) $(TXP) $(BRD) rxpanel/rxpanel.c rxpanel/cwpanel.c test/test_uikeys.c | build
	$(CC) $(CFLAGS) -DPMR171_RX_ONLY $^ -o $@
build/test_uiapps: $(UIA) $(UIK) $(KEY) rxpanel/rxpanel.c rxpanel/cwpanel.c test/test_uiapps.c | build
	$(CC) $(CFLAGS) $^ -o $@

# the Settings table; with the fork (uhsdr/, gitignored) also its fonts and the store's descriptor
ST_FONT ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_font_tables.c
ST_FORK = $(if $(wildcard $(ST_FONT)),-DST_FORK -I$(dir $(ST_FONT)) $(ST_FONT) $(dir $(ST_FONT))pmr171_font_big.c)
build/test_settings: settings/settings.c $(UIM) uikeys/uikeys.c test/test_settings.c | build
	$(CC) $(CFLAGS) $(filter-out $(ST_FONT) %/pmr171_font_big.c,$^) $(ST_FORK) -o $@   # a second build has both from the dependency file

# the FT8 screen's list as the glue loads it
FTLOAD = $(if $(wildcard $(FT8G_SRC)),build/uim_ftload.c)
build/uim_ftload.c: $(dir $(FT8G_SRC))pmr171_uimodes_glue.c test/glue_cut.awk | build
	grep '^#define FT_MAX' $< > $@
	awk -f test/glue_cut.awk -v re='^static (void ft_load[(]|char ft_text|um_ft8_line_t ft_l|uint8_t ft_idx)' $< >> $@
build/test_uimodes: $(UIM) uikeys/uikeys.c test/test_uimodes.c $(FTLOAD) | build
	$(CC) $(CFLAGS) -DFTLOAD='"$(abspath build/uim_ftload.c)"' $(UIM) uikeys/uikeys.c test/test_uimodes.c -o $@
build/test_uimodes_rxonly: $(UIM) uikeys/uikeys.c test/test_uimodes.c $(FTLOAD) | build
	$(CC) $(CFLAGS) -DPMR171_RX_ONLY -DFTLOAD='"$(abspath build/uim_ftload.c)"' $(UIM) uikeys/uikeys.c test/test_uimodes.c -o $@

build/test_lights: $(LGT) test/test_lights.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_rxsql: rxsql/rxsql.c rxsql/rxsql.h test/test_rxsql.c | build
	$(CC) $(CFLAGS) -Irxsql $(filter %.c,$^) -lm -o $@
RXSQL_D ?= ../uhsdr/mchf-eclipse/drivers/pmr171/
RXSQL_T = $(if $(wildcard $(RXSQL_D)pmr171_rxsql_glue.c),build/test_rxsql_glue)
test: $(RXSQL_T)
build/test_rxsql_glue: test/test_rxsql_glue.c $(wildcard test/rxsqlglue_stub/*.h) rxsql/rxsql.c rxsql/rxsql.h $(RXSQL_D)pmr171_rxsql_glue.c $(RXSQL_D)pmr171_rxsql_glue.h $(RXSQL_D)pmr171_cat_glue.c | build
	awk '/^static void glue_rx_ctl\(/{p=1} p&&/^    case RXP_SQL:/{print} p&&/^}/{exit}' $(RXSQL_D)pmr171_cat_glue.c > build/rxsql_set.c
	awk '/^int32_t Pmr171Cat_RxGet\(/{p=1} p&&/^    case RXP_SQL:/{print} p&&/^}/{exit}' $(RXSQL_D)pmr171_cat_glue.c > build/rxsql_get.c
	@test "$$(cat build/rxsql_set.c build/rxsql_get.c | grep -c .)" = 2 || { echo "rxsql glue: the squelch's set and read not found in $(RXSQL_D)pmr171_cat_glue.c"; exit 1; }
	$(CC) $(CFLAGS) -Itest/rxsqlglue_stub -I$(RXSQL_D) -Irxsql -DSQL_SET='"$(abspath build/rxsql_set.c)"' -DSQL_GET='"$(abspath build/rxsql_get.c)"' test/test_rxsql_glue.c $(RXSQL_D)pmr171_rxsql_glue.c rxsql/rxsql.c -lm -o $@
build/test_usercal: test/test_usercal.c meters/meters.c txprotect/txprotect.c $(EEC) $(SPL) $(RXSQL_D)pmr171_eepromcal_glue.c $(RXSQL_D)pmr171_usercal.h $(RXSQL_D)../ui/ui_configuration.c $(RXSQL_D)../../src/uhsdr_main.c | build
	awk '/^static u?int(8|16)_t fac_/{print} /^void Pmr171EepromCal_UserCalMove\(/{p=1} p{print} p&&/^}/{exit}' $(RXSQL_D)pmr171_eepromcal_glue.c > build/usercal_move.c
	grep '^    fac_ok = ' $(RXSQL_D)pmr171_eepromcal_glue.c > build/usercal_fac.c
	awk '/^void UiConfiguration_LoadEepromValues\(/{p=1} p&&/^}/{exit} p&&/^    (UiConfiguration_ReadConfigEntries|Pmr171EepromCal_[A-Za-z]+)\(/{print}' $(RXSQL_D)../ui/ui_configuration.c > build/usercal_load.c
	awk '/^ *(Pmr171EepromCal_LoadTx|UiDriver_Init)\(\);/{print}' $(RXSQL_D)../../src/uhsdr_main.c > build/usercal_main.c
	@test "$$(cat build/usercal_fac.c build/usercal_main.c | wc -l) $$(grep -c 'UserCalMove();' build/usercal_load.c)" = "3 1" || { echo "usercal: the start-up's calls not found"; exit 1; }
	$(CC) $(CFLAGS) -I$(RXSQL_D) -DMOVE_FN='"$(abspath build/usercal_move.c)"' -DFAC_LINE='"$(abspath build/usercal_fac.c)"' -DLOAD_CALLS='"$(abspath build/usercal_load.c)"' -DMAIN_CALLS='"$(abspath build/usercal_main.c)"' test/test_usercal.c meters/meters.c txprotect/txprotect.c $(EEC) softi2c/softi2c.c $(SPL) -lm -o $@
build/test_vox: $(VOX) test/test_vox.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_audiofx: $(AFX) test/test_audiofx.c audiofx/audiofx.h | build
	$(CC) $(CFLAGS) -Iaudiofx $(filter %.c,$^) -o $@ -lm
build/test_afxcomp: $(AFX) test/test_afxcomp.c audiofx/audiofx.h | build
	$(CC) $(CFLAGS) -Iaudiofx $(filter %.c,$^) -o $@ -lm
build/test_afxbp: $(AFX) test/test_afxbp.c audiofx/audiofx.h | build
	$(CC) $(CFLAGS) -Iaudiofx $(filter %.c,$^) -o $@ -lm
# cw-live: every CW filter path, as audio_filter.c lists them, passes the CW pitch through the radio's own code (pmr171_afx.c)
CWF_D = ../uhsdr/mchf-eclipse/drivers
build/test_cwfilt: $(AFX) test/test_cwfilt.c test/glue_cut.awk audiofx/audiofx.h $(CWF_D)/pmr171/pmr171_afx.c $(CWF_D)/pmr171/pmr171_afx.h $(CWF_D)/audio/audio_filter.c | build
	(echo 'static struct {'; awk '/^static struct [{]$$/{b="";p=1;next} p{b=b $$0 "\n"} p&&/^} bp;/{printf "%s", b; exit} p&&/^}/{p=0}' $(CWF_D)/pmr171/pmr171_afx.c; \
	  awk -f test/glue_cut.awk -v re='^(bool Pmr171Afx_EdgesOn|uint16_t Pmr171Afx_PathOffset|void Pmr171Afx_SetEdges|void Pmr171Afx_RxEdges)[(]' $(CWF_D)/pmr171/pmr171_afx.c) > build/cwfilt_cut.c
	awk '/^ *AUDIO_[0-9P]+K?HZ,.*FILTER_MASK_SSBCW/{id=$$1; sub(/,.*/,"",id); w=id; sub(/AUDIO_/,"",w); k=(w ~ /KHZ/)?1000:1; sub(/K?HZ/,"",w); sub(/P/,".",w); next} \
	  id&&/NULL, *[0-9]+ *$$/{o=$$NF; printf "{ %d, %d },\n", w*k+.5, o; id=""}' $(CWF_D)/audio/audio_filter.c > build/cwfilt_paths.c
	$(CC) $(CFLAGS) -Iaudiofx -Ibuild $(filter %.c,$(AFX)) test/test_cwfilt.c -o $@ -lm
build/test_bandpull: $(BPL) test/test_bandpull.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_opctl: $(OPC) $(OPR) test/test_opctl.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_opports: $(OPC) $(OPR) $(BTM) test/test_opports.c | build
	$(CC) $(CFLAGS) $^ -o $@
DTC      = datac/datac.c datac/datac_heap.c datac/datac_find.c
DTC_LD   = -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free
build/test_datac build/test_datac_c2: $(DTC) datac/ldpc16.c datac/ldpc16.h datac/datac.h datac/datac_heap.h test/test_datac.c $(C2_LIB) $(C2_TOOLS) | build
	$(CC) $(CFLAGS) -Idatac -isystem $(C2_DIR)/src -DC2_BIN='"$(abspath $(C2_BUILD))/src"' $(if $(findstring _c2,$@),-DDATAC_RX_CODEC2) -DTMP_DIR='"$(abspath build)/datac-tmp$(findstring _c2,$@)"' $(DTC) datac/ldpc16.c test/test_datac.c $(C2_LIB) $(DTC_LD) -o $@ -lm
build/test_arena: $(ARN) test/test_arena.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/ftl/%.o: $(FTL_DIR)/%.c | build
	@mkdir -p $(dir $@)
	$(CC) $(FTL_CFLAGS) -c $< -o $@
build/test_fxring: ft8/fx_ring.c test/test_fxring.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm

build/test_power: $(PWK) test/test_power.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_fxclock: ft8/fx_clock.c test/test_fxclock.c ft8/fx_clock.h oproto/oproto.h | build
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@

# the decoder with its state in reach; and again under the sanitizers
FXDEC_SRC = $(ARN) $(filter-out ft8/fx_dec.c ft8/fx_engine.c,$(FX)) test/test_fxdec.c $(FTL_OBJ)
build/test_fxdec: $(FXDEC_SRC) ft8/fx_dec.c ft8/fx_engine.c $(FX_H) | build
	$(CC) $(CFLAGS) $(FXDEC_SRC) -o $@ -lm
build/test_fxdec_san: $(FXDEC_SRC) ft8/fx_dec.c ft8/fx_engine.c $(FX_H) | build
	$(CC) $(CFLAGS) -O1 -g -Wno-format-truncation -fsanitize=address,undefined -fno-sanitize-recover=all $(FXDEC_SRC) -o $@ -lm
test: build/test_fxdec build/test_fxdec_san
# The sanitizers reserve terabytes of address space, so this can't start under ulimit -v (tools/capped.sh in a CI container).
.PHONY: run-fxdec-san
run-fxdec-san: build/test_fxdec_san
	timeout 900 ./build/test_fxdec_san
build/test_ft8: $(ARN) $(FX) test/test_ft8.c $(FTL_OBJ) $(FX_H) | build
	$(CC) $(CFLAGS) $(filter %.c %.o,$^) -o $@ -lm

build/test_sbflip: sbflip/sbflip.c sbflip/sbflip.h $(ARN) $(FX) $(JS8) $(JS8_TAB) olivia/ol_core.c olivia/ol_tx.c test/test_sbflip.c $(FTL_OBJ) $(FX_H) | build
	$(CC) $(CFLAGS) -Ijs8 -Iolivia $(filter %.c %.o,$^) -o $@ -lm

build/test_fxrun: $(ARN) $(FX) ft8/fx_run.c test/test_fxrun.c $(FTL_OBJ) $(FX_H) | build
	$(CC) $(CFLAGS) $(filter %.c %.o,$^) -o $@ -lm
$(JS8_TAB): ../tools/js8/gen_tables.py $(JS8_DIR)/JS8.cpp $(JS8_DIR)/varicode.cpp $(JS8_DIR)/jsc_map.cpp | build
	python3 -I ../tools/js8/gen_tables.py $(JS8_DIR) $@
build/test_js8: $(ARN) $(JS8) $(JS8_TAB) ft8/fx_ring.c test/test_js8.c build/ftl/fft/kiss_fft.o build/ftl/fft/kiss_fftr.o | build
	$(CC) $(CFLAGS) -Iarena -Ijs8 -I$(FTL_DIR) $^ -o $@ -lm
# the radio's word list, as its image builds it: the words of radio_words.txt, the grids by rule (test_js8_words pins it)
build/js8_tables_radio.c: ../tools/js8/gen_tables.py ../tools/js8/radio_words.txt $(JS8_DIR)/JS8.cpp $(JS8_DIR)/varicode.cpp $(JS8_DIR)/jsc_map.cpp | build
	python3 -I ../tools/js8/gen_tables.py $(JS8_DIR) $@ --keep ../tools/js8/radio_words.txt
build/test_js8_words: $(ARN) js8/js8_msg.c js8/js8.h js8/js8_msg.h js8/js8_tables.h build/js8_tables_radio.c test/test_js8_words.c test/data/js8_corpus.txt test/data/js8_corpus_full.txt test/data/js8_ham_lines.txt test/data/js8_ham_lines_full.txt $(JS8_DIR)/jsc_map.cpp | build
	$(CC) $(CFLAGS) -Iarena -Ijs8 $(filter build/js8_tables_radio.c test/test_js8_words.c,$^) -o $@ -lm
test: build/test_js8_words
# from inside js8_modem.c, with the overflow checks and a call at every function's start (it counts frames made again)
build/test_js8_state: $(ARN) js8/js8_modem.c js8/js8.h js8/js8_tables.h sbflip/sbflip.c $(JS8_TAB) test/test_js8_state.c build/ftl/fft/kiss_fft.o build/ftl/fft/kiss_fftr.o | build
	$(CC) $(CFLAGS) -fsanitize=undefined,float-cast-overflow -fno-sanitize-recover=all -finstrument-functions -Iarena -Ijs8 -Isbflip -I$(FTL_DIR) $(filter-out js8/%,$(filter %.c %.o,$^)) -o $@ -lm
test: build/test_js8_state
# all speeds at once, from inside js8_modem.c too
build/test_js8_all: $(ARN) js8/js8_modem.c js8/js8.h js8/js8_tables.h sbflip/sbflip.c $(JS8_TAB) test/test_js8_all.c build/ftl/fft/kiss_fft.o build/ftl/fft/kiss_fftr.o | build
	$(CC) $(CFLAGS) -fsanitize=undefined,float-cast-overflow -fno-sanitize-recover=all -Iarena -Ijs8 -Isbflip -I$(FTL_DIR) $(filter-out js8/%,$(filter %.c %.o,$^)) -o $@ -lm
test: build/test_js8_all
build/test_js8run: $(ARN) $(JS8) $(JS8_TAB) js8/js8_run.c js8/js8_run.h test/test_js8run.c build/ftl/fft/kiss_fft.o build/ftl/fft/kiss_fftr.o | build
	$(CC) $(CFLAGS) -Iarena -Ijs8 -I$(FTL_DIR) $(filter %.c %.o,$^) -o $@ -lm
# js8-keypad: messages written on the radio, every key in every state
JS8C_SRC = js8/js8_compose.c js8/js8_run.c t9/t9.c t9/t9_words.c t9/t9_noen.c cwtext/ita2.c   # t9 as the radio links it
build/test_js8_compose: $(ARN) js8/js8_modem.c js8/js8_msg.c js8/js8_station.c build/js8_tables_radio.c $(JS8C_SRC) js8/js8_compose.h js8/js8_run.h test/test_js8_compose.c build/ftl/fft/kiss_fft.o build/ftl/fft/kiss_fftr.o | build
	$(CC) $(CFLAGS) -Iarena -Ijs8 -I$(FTL_DIR) $(filter %.c %.o,$^) -Wl,--wrap=js8_build -o $@ -lm
test: build/test_js8_compose
# JS8's decode table: ten slots of four signals a cell, each submode
js8-table: build/test_js8
	timeout 900 ./build/test_js8 --table
# our JS8 code on the M7 at -Os, the tables apart
js8-size: $(JS8_TAB) | build
	@mkdir -p build/m7
	for f in $(JS8); do $(M7) -std=c11 -Wall -Wextra -Werror -Iarena -Ijs8 -I$(FTL_DIR) -c $$f -o build/m7/$$(basename $$f .c).o || exit 1; done
	$(M7) -std=c11 -Ijs8 -c $(JS8_TAB) -o build/m7/js8_tables.o
	arm-none-eabi-size $(addprefix build/m7/,$(addsuffix .o,$(basename $(notdir $(JS8))))) build/m7/js8_tables.o
	@cat build/m7/js8_*.su | sort -k2 -n -r | head -4
# the decode table, ten slots of six signals a cell (a minute or two)
wspr-table: build/test_wspr
	timeout 900 ./build/test_wspr --table
# what each speed setting costs in hits and takes in time (a minute or two)
wspr-speed: build/test_wspr
	timeout 900 ./build/test_wspr --speed

build/test_wspr: $(ARN) $(WSPR) test/test_wspr.c wspr/wspr.h arena/arena.h ft8/fx_clock.c ft8/fx_clock.h | build
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ -lm

$(C2_LIB) $(C2_TOOLS) &:
	cmake -S $(C2_DIR) -B $(C2_BUILD) -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DUNITTEST=OFF > /dev/null
	$(MAKE) -s -C $(C2_BUILD) -j2 codec2 freedv_data_raw_tx freedv_data_raw_rx ch > /dev/null

codec2-host: $(C2_LIB) $(C2_TOOLS)

# datac-rx: the same noisy bursts received on our decoder's path and codec2's
.PHONY: datac-rx
datac-rx: build/test_datac_rx build/test_datac_rx_c2
	timeout 1200 ./build/test_datac_rx
	timeout 1200 ./build/test_datac_rx_c2
build/test_datac_rx build/test_datac_rx_c2: $(DTC) datac/ldpc16.c datac/ldpc16.h datac/datac.h datac/datac_heap.h test/test_datac_rx.c $(C2_LIB) | build
	$(CC) $(CFLAGS) -Idatac -isystem $(C2_DIR)/src $(if $(findstring _c2,$@),-DDATAC_RX_CODEC2) $(DTC) datac/ldpc16.c test/test_datac_rx.c $(C2_LIB) $(DTC_LD) -o $@ -lm

# data-busy: the ARQ's busy detector (datac/busy.c), docs/arq-design.md §2
test: run-busy
check: check-busy
.PHONY: run-busy check-busy
run-busy: build/test_busy
	timeout 900 ./build/test_busy
check-busy:
	$(CC) $(CFLAGS) -Idatac -fsyntax-only datac/busy.c
build/test_busy: datac/busy.c datac/busy.h $(DTC) datac/ldpc16.c datac/ldpc16.h datac/datac.h datac/datac_heap.h test/test_busy.c $(C2_LIB) | build
	$(CC) $(CFLAGS) -Idatac -isystem $(C2_DIR)/src datac/busy.c $(DTC) datac/ldpc16.c test/test_busy.c $(C2_LIB) $(DTC_LD) -o $@ -lm
datac-table: build/test_datac
	timeout 1800 ./build/test_datac --table

ft8-table: build/test_ft8
	timeout 900 ./build/test_ft8 --table
build/test_navtex: $(NTX) test/test_navtex.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm
build/test_dsc: $(DSCM) test/test_dsc.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm
build/test_hell: $(HELL) hell/font.inc test/test_hell.c | build
	$(CC) $(CFLAGS) $(HELL) test/test_hell.c -o $@ -lm
build/test_gps: gps/gps.c test/test_gps.c | build
	$(CC) $(CFLAGS) gps/gps.c test/test_gps.c -o $@ -lm

build/test_sat: sat/sat.c sat/sat_look.c sat/sat.h test/test_sat.c | build
	$(CC) $(CFLAGS) -Isat sat/sat.c sat/sat_look.c test/test_sat.c -o $@ -lm

build/test_decrx: $(DECRX) $(OPR) hell/font.inc test/test_decrx.c | build
	$(CC) $(CFLAGS) $(DECRX) $(OPR) test/test_decrx.c -o $@ -lm
build/test_packet: $(PKT) test/test_packet.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm
build/test_kissport: $(KPT) $(OPR) test/test_kissport.c | build
	$(CC) $(CFLAGS) $^ -o $@
# bye-simple: the USB queue with the glue's real routing, gate, CAT hand-off, FT-817 buffer and
# port_closed, cut out by test/glue_cut.awk (review-264b N5); -DUSBQ_AS_MASTER: no BYE ends the claim
build/test_usbq: oproto/usbq.c oproto/usbq.h cat/cat_proto.c $(KPT) $(OPR) test/test_usbq.c test/glue_cut.awk $(OPG_SRC) $(CATG_SRC) $(FT817_SRC) $(CATDRV_SRC) | build
	awk -f test/glue_cut.awk -v re='^(#define CAT_BUFFER_SIZE|__IO (uint8_t|int32_t) cat_|static uint32_t CatDriver_InterfaceBufferHasData[(]|static int cat_buffer_remove[(]|int CatDriver_InterfaceBufferAddData[(])' $(CATDRV_SRC) > build/usbq_glue.c
	awk -f test/glue_cut.awk -v re='^(static uint8_t ft817_(tag[[]|run[[]|key_port;)|static volatile uint32_t ft817_(put|fall|new)_n;|static volatile bool ft817_(fell|waited);|static uint32_t ft817_(key_at;|at[[])|static void ft817_drop[(]|static bool ft817_key_rts;|(void|bool) Ft817Cat_(NoteFall|TxOnCat)[(]|bool Ft817Cat_(TakeFall|KeyRts|KeyedNext)[(]|uint32_t Ft817Cat_KeyAt[(]|uint8_t Ft817Cat_KeyPort[(]|int Ft817Cat_AddDataOn[(]|uint32_t Ft817Cat_Room[(]|void Ft817Cat_DropPort[(]|void Ft817Cat_DropPtt[(])' $(FT817_SRC) >> build/usbq_glue.c
	grep -E '^#define PMR171_CAT_IDLE_' $(CATG_SRC) >> build/usbq_glue.c
	awk -f test/glue_cut.awk -v re='^(static volatile uint32_t (rx_in|cat_fall_at|usb_fall_ms|usb_cat_n);|static uint32_t rx_at[[]|static volatile bool (cat_fell|usb_dtr);|static uint32_t (rx_out|cat_ptt_at|idle_n[^;]*);|static bool idle_was[[]|static bool cw_fell[[]|static uint32_t cw_fall[[]|static enum cat_iface cat_text_iface;|static uint32_t cat_text_at;|static enum cat_iface (cat|ft817)_ptt_iface;|static volatile uint32_t rx_first_ms;|static uint32_t pmr_ring_room[(]|struct stock_at [{]|static volatile struct stock_at |static void stock_count[(]|static bool (stock|link)_first[(]|static uint32_t ft817_no_key[(]|static volatile bool usb_ft_off;|static void note_ft_off[(]|static int (pmr_ring_put|ft817_put|cat_fall_take)[(]|static void (cat_take|usb_dropped|cat_dtr_gone|cat_link_gone|cat_tx_idle|ft817_service)[(]|void Pmr171Cat_(Usb(Receive|Lines|Fall|Stop)|PortSilent)[(]|uint32_t Pmr171Cat_LinkAt[(]|int Pmr171Cat_(KeyedOn|Usb(LinkMay|Unread|HandOff))[(]|void Pmr171Cat_UsbLost[(])' $(CATG_SRC) >> build/usbq_glue.c
	awk -f test/glue_cut.awk -v re='^(static bool kiss_edge;|static (uint32_t|void|bool) (kiss_goes_on|opq_lock|opq_unlock|opq_wants|opq_link|opq_cat|opq_cat_len|opq_cat_lost|opq_stop|opq_hold|opq_cut|opq_fall|opq_resume|usb_busy|kiss_rx|kiss_access|port_closed|link_closed|usb_pass)[(]|static const struct usbq_io opq_io|static uint8_t link_hello_why[(]|void Pmr171Oproto_CatStop[(]|int Pmr171Oproto_Usb(Receive|Queued)[(]|void Pmr171Oproto_UsbLines[(])' $(OPG_SRC) >> build/usbq_glue.c
	tr -d '\r' < $(OPG_SRC) | awk '/^void Pmr171Oproto_Poll[(]/ { f = 1 } f && /^    if [(]!inited[)] [{]$$/ { p = 1 } p { print } p && /^    }$$/ { exit }' > build/usbq_init.c
	grep -q oproto_link_init build/usbq_init.c
	$(CC) $(CFLAGS) -DUSBQ_GLUE='"$(abspath build/usbq_glue.c)"' -DUSBQ_INIT='"$(abspath build/usbq_init.c)"' -Icat oproto/usbq.c $(KPT) $(OPR) cat/cat_proto.c test/test_usbq.c -o $@
# usb-rx-flow: the USB serial port taking packets only when there is room: the real code from the
# endpoint (usbd_cdc_if.c) to every reader (the stock CAT, FT-817, the link, KISS),
# cut out as test_usbq's, against a model of the endpoint and the computer
CDCIF_SRC ?= ../uhsdr/mchf-eclipse/drivers/usb/app/usbd_cdc_if.c
USBDCONF_SRC ?= ../uhsdr/mchf-eclipse/basesw/ovi40-h7/Src/usbd_conf.c
CATPAR = cat/cat_proto.c
test: run-usbrx-glue
run-usbrx-glue: build/test_usbrx_glue
	timeout 900 ./build/test_usbrx_glue
build/test_usbrx_glue: oproto/usbq.c oproto/usbq.h $(KPT) $(OPR) $(CATPAR) test/test_usbrx_glue.c test/glue_cut.awk $(OPG_SRC) $(CATG_SRC) $(FT817_SRC) $(CATDRV_SRC) $(CDCIF_SRC) $(USBDCONF_SRC) | build
	tr -d '\r' < $(USBDCONF_SRC) | awk -f test/glue_cut.awk -v re='^void HAL_PCD_(Suspend|Resume|Reset)Callback[(]' > build/usbrx_pcd.c
	tr -d '\r' < $(CDCIF_SRC) | awk -f test/glue_cut.awk -v re='^(uint8_t User[RT]xBufferFS|uint32_t CDC_Tx_(PtrIn|PtrOut|Length) |uint8_t  CDC_Tx_State|static uint16_t CDC_Tx_LastLen|static volatile uint8_t CDC_Rx_Held|static volatile uint32_t CDC_Rx_HeldMs|static void CDC_(Rx_Next|InitiateTransmit|Handle_USBAsynchXfer) ?[(]|void CDC_Rx_(Start|Poll)[(]|int CDC_(Rx_IsHeld|Tx_Wait)[(]|uint32_t CDC_Tx_Free[(]|uint8_t CDC_Transmit_FS[(]|static int8_t +CDC_(Init_FS|Receive_FS|DataIn|SOF) ?[(])' > build/usbrx_cdc.c
	awk -f test/glue_cut.awk -v re='^(__IO (uint8_t|int32_t) cat_|static (uint8_t|uint32_t) CatDriver_InterfaceBuffer(HasData|GetData)[(]|static int cat_buffer_remove[(]|static void (cat_buffer_reset|cat_driver_sync_data|CatDriver_CatEnableTX|CatDriver_PttOnCommand)[(]|int CatDriver_InterfaceBufferAddData[(])' $(CATDRV_SRC) > build/usbrx_drv.c
	awk -f test/glue_cut.awk -v re='^(static uint8_t ft817_(tag[[]|run[[]|key_port;)|static volatile uint32_t ft817_(put|fall|new)_n;|static volatile bool ft817_(fell|waited);|static uint32_t ft817_(key_at;|at[[])|static void ft817_drop[(]|static bool ft817_key_rts;|void Ft817Cat_(NoteFall|NoteNew|DropOld|UsbResumed)[(]|bool Ft817Cat_(TakeFall|KeyRts|KeyedNext|PttLate|TxOnCat)[(]|uint32_t Ft817Cat_KeyAt[(]|uint8_t Ft817Cat_KeyPort[(]|int Ft817Cat_AddDataOn[(]|uint32_t Ft817Cat_Room[(]|void Ft817Cat_DropPort[(]|void Ft817Cat_DropPtt[(])' $(FT817_SRC) > build/usbrx_ft817.c
	awk -f test/glue_cut.awk -v re='^(static volatile (uint8_t  rx_buf|uint32_t rx_head)|static volatile uint32_t (usb_cat_n;|rx_in;|rx_first_ms;|cat_fall_at;|usb_fall_ms;|rx_new_head,)|static volatile bool (cat_fell|usb_dtr|pmr_open|usb_new);|static bool cw_fell[[]|static uint32_t cw_fall[[]|static enum cat_iface cat_text_iface;|static uint32_t cat_text_at;|static uint32_t (rx_out;|cat_ptt_at;|pmr_last_ms;|rx_chunk_ms;|rx_at[[]|pass_ms,)|int Pmr171Cat_PttLate[(]|static enum cat_iface (cat|ft817)_ptt_iface;|static uint32_t pmr_ring_room[(]|struct stock_at [{]|static volatile struct stock_at |static void stock_count[(]|static bool (stock|link)_first[(]|static uint32_t ft817_no_key[(]|static volatile bool usb_ft_off;|static void note_ft_off[(]|static int (pmr_ring_put|ft817_put|cat_fall_take)[(]|static void (cat_take|usb_dropped|cat_dtr_gone|cat_link_gone|ft817_service|cat_usb_service|pmr_frame_poll|glue_send|glue_set_ptt)[(]|void Pmr171Cat_(Usb(Receive|Lines|Fall|Stop|Resumed|New)|PortSilent)[(]|uint32_t Pmr171Cat_LinkAt[(]|int Pmr171Cat_(KeyedOn|Usb(LinkMay|Unread|HandOff|Room))[(]|void Pmr171Cat_UsbLost[(]|void CatDriver_HandleProtocol[(]void[)]$$)' $(CATG_SRC) > build/usbrx_cat.c
	awk -f test/glue_cut.awk -v re='^(static bool kiss_edge;|static (uint32_t|void|bool) (kiss_goes_on|opq_lock|opq_unlock|opq_wants|opq_link|opq_cat|opq_cat_len|opq_cat_lost|opq_stop|opq_hold|opq_cut|opq_fall|opq_resume|usb_busy|kiss_rx|kiss_access|port_closed|link_closed|usb_pass)[(]|static const struct usbq_io opq_io|static uint8_t link_hello_why[(]|void Pmr171Oproto_CatStop[(]|int Pmr171Oproto_Usb(Receive|Queued)[(]|uint32_t Pmr171Oproto_UsbRoom[(]|void Pmr171Oproto_Usb(Lines|Resumed|New)[(])' $(OPG_SRC) > build/usbrx_link.c
	cat $(CDCIF_SRC) $(CATDRV_SRC) $(CATG_SRC) | tr -d '\r' | grep -E '^#define (APP_[RT]X_DATA_SIZE|CDC_TX_WAIT_MS|CDC_RX_AGAIN_MS|PTT_LATE_MS|PMR171_CAT_IDLE_CW_MS|CAT_BUFFER_SIZE|CAT_DRIVER_TIMEOUT|PMR171_RX_SIZE|PMR171_FRAME_IDLE_MS) ' > build/usbrx_defs.h
	$(CC) $(CFLAGS) -Wno-sign-compare -Icat -Ibuild oproto/usbq.c $(KPT) $(OPR) $(CATPAR) test/test_usbrx_glue.c -o $@
build/test_beacon: $(BCN) packet/beacon.h test/test_beacon.c | build
	$(CC) $(CFLAGS) $(BCN) test/test_beacon.c -o $@
# il2p: IL2P framing, its Reed-Solomon and the shared receive path (host)
IL2P     = packet/rs.c packet/il2p.c packet/fx25.c packet/pktrx.c packet/ax25.c packet/afsk.c
test: run-il2p
run-il2p: build/test_il2p
	timeout 900 ./build/test_il2p
build/test_il2p: $(IL2P) packet/rs.h packet/il2p.h packet/fx25.h packet/pktrx.h test/test_il2p.c | build
	$(CC) $(CFLAGS) $(IL2P) test/test_il2p.c -o $@ -lm

# fx25: FX.25 receive in the shared receive path (host)
test: run-fx25
run-fx25: build/test_fx25
	timeout 900 ./build/test_fx25
build/test_fx25: $(IL2P) packet/rs.h packet/il2p.h packet/fx25.h packet/pktrx.h test/test_fx25.c | build
	$(CC) $(CFLAGS) $(IL2P) test/test_fx25.c -o $@ -lm
# NavTex characters and DSC calls right against SNR (a minute or two)
decoders-table: build/test_navtex build/test_dsc
	timeout 900 ./build/test_navtex --table
	timeout 900 ./build/test_dsc --table
# each decoder on the M7 at -Os (code), and one of each receiver's RAM (dc_ram)
DCM = fsk/fsk.c navtex/navtex.c dsc/dsc.c hell/hell.c packet/afsk.c
decoders-size: | build
	printf '#include "navtex.h"\n#include "dsc.h"\n#include "hell.h"\nstruct navtex_rx dc_navtex; struct dsc_rx dc_dsc; struct hell_rx dc_hell; struct hell_tx dc_hell_tx;\n' > build/dc_ram.c
	for f in $(DCM) build/dc_ram.c; do arm-none-eabi-gcc -std=c11 -Os -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard \
	  -ffunction-sections -fdata-sections -Wall -Wextra -Werror -Ifsk -Inavtex -Idsc -Ihell -Ipacket -c $$f -o build/dc_$$(basename $$f .c).arm.o || exit 1; done
	arm-none-eabi-size -t $(addprefix build/dc_,$(addsuffix .arm.o,$(basename $(notdir $(DCM))))) build/dc_dc_ram.arm.o
	arm-none-eabi-nm -S --size-sort build/dc_dc_ram.arm.o
# the modem's decode table, 500 frames a cell (a few minutes)
packet-table: build/test_packet
	timeout 900 ./build/test_packet --table
# the demodulator's sensitivity at 12 kHz, not in the suite (a few minutes; "build/bench_afsk noise" counts false frames)
build/bench_afsk: packet/afsk.c packet/ax25.c packet/aprs.c test/bench_afsk.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm
afsk-bench: build/bench_afsk
	timeout 1800 ./build/bench_afsk
# the module on the M7 at -Os, and one receive channel's RAM
packet-size: | build
	printf '#include "afsk.h"\n#include "ax25.h"\nstruct afsk_demod pk_dm; struct afsk_fir pk_fir; struct hdlc_multi pk_hm;\n' > build/pk_ram.c
	for f in $(PKT) build/pk_ram.c; do arm-none-eabi-gcc -std=c11 -Os -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard \
	  -ffunction-sections -fdata-sections -Wall -Wextra -Werror -Ipacket -c $$f -o build/$$(basename $$f .c).arm.o || exit 1; done
	arm-none-eabi-size -t $(addprefix build/,$(addsuffix .arm.o,$(basename $(notdir $(PKT))))) build/pk_ram.arm.o
build/test_codec: $(COD) softi2c/softi2c.c test/test_codec.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_spkvol: codec/spkvol.c test/test_spkvol.c | build
	$(CC) $(CFLAGS) $^ -o $@ -lm

build/test_si5351: test/test_si5351.c $(SIP) $(TUN) $(SI5351) | build
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-float-conversion -Itest/si5351_stub \
	  -I$(dir $(SI5351)) -DSI5351_SRC='"$(abspath $(SI5351))"' test/test_si5351.c $(SIP) $(TUN) -lm -o $@

# the glue is built from a copy so its includes come from the host stubs, not its own folder
build/test_osc_own: test/test_osc_own.c $(OSCG_SRC) $(dir $(OSCG_SRC))pmr171_osc_glue.h $(SIP) $(TUN) $(SI5351) | build
	mkdir -p build/oscg && cp $(OSCG_SRC) build/oscg/pmr171_osc_glue.c
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-float-conversion -Itest/si5351_stub -I$(dir $(SI5351)) -I$(dir $(OSCG_SRC)) \
	  -DSI5351_SRC='"$(abspath $(SI5351))"' test/test_osc_own.c build/oscg/pmr171_osc_glue.c $(SIP) $(TUN) -lm -o $@
run-oscown: $(OSCG_T)
	$(if $(OSCG_T),./build/test_osc_own,@echo "osc-own: skipped, no $(OSCG_SRC)")
	sh test/test_osc_guard.sh ../tools/check-legacy-symbols.sh ../tools/legacy-symbols.txt build/oscguard
	sh test/test_save_result.sh
test: run-oscown

# store-id-check: no two PMR-171 settings share a store id, and none reaches EEPROM_FIRST_UNUSED
run-storeids:
	sh test/test_store_ids.sh ../tools/check-store-ids.py ../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.h build/storeids
test: run-storeids

build/test_flash_store: test/test_flash_store.c ../tools/swd/storedump.c chanstore/chanstore.c chanstore/chs2.c $(wildcard test/flash_stub/*.h) $(FLASH_SRC) $(dir $(FLASH_SRC))../config_storage.h | build build/storedump
	$(CC) $(CFLAGS) $(FLASH_CFLAGS) -DSTM32H7 -DPMR171_BOARD -Itest/flash_stub -I$(dir $(FLASH_SRC)) -I$(dir $(FLASH_SRC))../../drivers/pmr171 \
	  -DFLASH_SRC='"$(abspath $(FLASH_SRC))"' -DCONFIG_STORAGE_SRC='"$(abspath $(dir $(FLASH_SRC))../config_storage.h)"' \
	  test/test_flash_store.c chanstore/chanstore.c chanstore/chs2.c -o $@

# tools/swd/storedump: the stores of a saved sectors 10-13 image, read by the fork's v1 page reader,
# chanstore.c and chs2.c (store-run.sh step 3's compare)
build/storedump: ../tools/swd/storedump.c chanstore/chanstore.c chanstore/chs2.c $(wildcard test/flash_stub/*.h) $(FLASH_SRC) $(dir $(FLASH_SRC))../config_storage.h | build
	$(CC) $(CFLAGS) $(FLASH_CFLAGS) -DSTM32H7 -DPMR171_BOARD -Itest/flash_stub -I$(dir $(FLASH_SRC)) -I$(dir $(FLASH_SRC))../../drivers/pmr171 \
	  -DFLASH_SRC='"$(abspath $(FLASH_SRC))"' -DCONFIG_STORAGE_SRC='"$(abspath $(dir $(FLASH_SRC))../config_storage.h)"' \
	  ../tools/swd/storedump.c chanstore/chanstore.c chanstore/chs2.c -o $@

# save-result: the settings save, its hash and the autosave as the radio runs them, cut from ui_configuration.c and
# ui_driver.c, over the real store on test_flash_store.c's flash
SR_CFG = $(SR_UI:ui_driver.c=ui_configuration.c)
SR_MAIN = $(dir $(FLASH_SRC))../../src/uhsdr_main.c
build/test_save_result: mainview/mainview.c $(SR_MAIN) test/test_save_result.c test/test_flash_store.c test/glue_cut.awk uitime/uitime.h chanstore/chanstore.c chanstore/chs2.c $(wildcard test/flash_stub/*.h) $(FLASH_SRC) $(SR_UI) $(SR_CFG) $(SR_UI:ui_driver.c=radio_management.c) | build
	awk '/^static uint16_t UiWriteSettingEEPROM_UInt16\(uint16_t addr, uint16_t set_val\)/{p=1} p&&/^#ifdef PMR171_BOARD/{exit} p{print}' $(SR_CFG) > build/sr_save.c
	awk '/^static uint16_t __attribute__ \(\(noinline\)\) UiWriteSettingEEPROM_UInt32_16/{p=1} p&&/^#if 0/{exit} p{print}' $(SR_CFG) >> build/sr_save.c
	awk '/^static uint16_t UiWriteSettingEEPROM_Filter\(/{p=1} p{print} p&&/^}/{exit}' $(SR_CFG) >> build/sr_save.c
	awk '/^#define STORE_NOT_OLD/{p=1} p&&/^#endif/{exit} p{print}' $(SR_CFG) >> build/sr_save.c
	awk '/^uint16_t UiConfiguration_WriteConfigEntryData\(/{p=1} p{print} p&&/^}/{exit}' $(SR_CFG) >> build/sr_save.c
	awk '/^\/\/ save-result: a save.s result/||/^uint16_t UiConfiguration_WriteConfigEntries\(/{p=1} p&&/^#ifdef PMR171_BOARD/{exit} p{print}' $(SR_CFG) >> build/sr_save.c
	awk '/^uint32_t UiConfiguration_SettingsHash\(/{p=1} p{print} p&&/^}/{exit}' $(SR_CFG) >> build/sr_save.c
	awk '/^uint16_t UiConfiguration_SaveEepromValues\(/{p=1} p{print} p&&/^}/{exit}' $(SR_CFG) >> build/sr_save.c
	awk -f test/glue_cut.awk -v re='^int mv_cfg_has_record[(]' mainview/mainview.c > build/sr_load.c
	awk -f test/glue_cut.awk -v re='^(static )?(void|bool|int32_t) (__attribute__ [(][(]noinline[)][)] )?(UiReadSettingEEPROM_(UInt8|UInt8x2|UInt16|Int16|UInt32_16|Int32_16)|UiConfiguration_(ReadConfigEntryData|ReadConfigEntries|NeedsDefaultIndex|HasRecord))[(]|^(static uint16_t in_use|uint16_t UiConfiguration_ReadInUse|const ConfigEntryDescriptor[*] UiConfiguration_GetEntry)[(]' $(SR_CFG) >> build/sr_load.c
	awk '/^\/\/ parity-fix-2: the settings saved once they/{p=1} p&&/^#define UI_NOTE_HOLD_MS/{exit} p{print}' $(SR_UI) > build/sr_auto.c
	awk -f test/glue_cut.awk -v re='^(static )?(bool|void) UiDriver_(TellNotSaved|SaveConfiguration|SaveForRestart|PowerDownCleanup)[(]' $(SR_UI) > build/sr_off.c
	awk '/^bool RadioManagement_TxStale\(/{p=1} p{print} p&&/^}/{exit}' $(SR_UI:ui_driver.c=radio_management.c) > build/sr_ptt.c
	@test -s build/sr_ptt.c || { echo "save result: TxStale not found"; exit 1; }
	awk '/^volatile uint32_t pmr171_startroll/{p=1} p&&/^#endif/{exit} p{print}' $(SR_MAIN) > build/sr_start.c
	@test -s build/sr_start.c || { echo "save result: the store's start not found"; exit 1; }
	$(CC) $(CFLAGS) $(FLASH_CFLAGS) -DSTM32H7 -DPMR171_BOARD -Itest/flash_stub -Itest -Iuitime -I$(dir $(FLASH_SRC)) -I$(dir $(FLASH_SRC))../../drivers/pmr171 \
	  -DFLASH_SRC='"$(abspath $(FLASH_SRC))"' -DCONFIG_STORAGE_SRC='"$(abspath $(dir $(FLASH_SRC))../config_storage.h)"' \
	  -DSR_SAVE_C='"$(abspath build/sr_save.c)"' -DSR_LOAD_C='"$(abspath build/sr_load.c)"' -DSR_AUTO_C='"$(abspath build/sr_auto.c)"' -DSR_PTT_C='"$(abspath build/sr_ptt.c)"' -DSR_START_C='"$(abspath build/sr_start.c)"' -DSR_OFF_C='"$(abspath build/sr_off.c)"' test/test_save_result.c chanstore/chanstore.c chanstore/chs2.c -o $@

# count-freeze: a store saved by this version, loaded by test.14's and test.15's own code (test/step_back.sh)
STEPB_SRC = $(sort $(TXPR) chanstore/chanstore.c chanstore/chs2.c)
build/stepb_here: test/test_stepback.c test/step_back.sh test/glue_cut.awk test/test_flash_store.c mainview/mainview.c $(SR_CFG) $(STEPB_SRC) $(WSET) $(RXV) $(WTAB) $(PWRT) $(EXP) $(EEC) Makefile | build
	CC_FLAGS='$(CFLAGS) $(FLASH_CFLAGS)' bash test/step_back.sh here "" $@ $(STEPB_SRC) $(sort $(WSET) $(RXV) $(WTAB) $(PWRT) $(EXP) $(EEC))
build/stepb_t14 build/stepb_t15: build/stepb_%: test/test_stepback.c test/step_back.sh test/glue_cut.awk Makefile | build
	CC_FLAGS='$(CFLAGS) $(FLASH_CFLAGS)' bash test/step_back.sh $* $(OLD_$*) $@ $(STEPB_SRC)
build/stepb_t16: test/test_stepback.c test/step_back.sh test/glue_cut.awk Makefile | build
	CC_FLAGS='$(CFLAGS) $(FLASH_CFLAGS)' bash test/step_back.sh t16 $(OLD_t16) $@ $(STEPB_SRC) $(sort $(WSET) $(RXV) $(WTAB) $(PWRT) $(EXP) $(EEC))
run-stepback: build/stepb_here $(if $(OLD_t14),build/stepb_t14) $(if $(OLD_t15),build/stepb_t15) $(if $(OLD_t16),build/stepb_t16)
	./build/stepb_here
	$(if $(OLD_t14),./build/stepb_here write | ./build/stepb_t14,$(call NO_TAG,step back,14))
	$(if $(OLD_t15),./build/stepb_here write | ./build/stepb_t15,$(call NO_TAG,step back,15))
	$(if $(OLD_t16),./build/stepb_here write | ./build/stepb_t16,$(call NO_TAG,step back,16))
test: run-stepback

# firmware/cat on a pty with a stub radio, driven by rigctl (tools/catsim/)
SIM = ../tools/catsim/catsim.c ../tools/catsim/catsim_bound.c
build/catsim: $(CORE) txpolicy/txpolicy.c $(SIM) | build
	$(CC) $(CFLAGS) $^ -lutil -o $@

hamlib: build/catsim
	timeout 600 ../tools/catsim/hamlib.sh ./build/catsim 40001

build:
	@mkdir -p build

# crypt (hop-crypt): over Monocypher (submodule, CC0 or BSD-2-Clause), built
# from source with its own flags. Its own lines, so test and check gain it
# without touching their lists.
CRY      = crypt/crypt.c
MONO_DIR = third_party/monocypher/src
MONO_INC = -I$(MONO_DIR) -I$(MONO_DIR)/optional
MONO_OBJ = build/mono/monocypher.o build/mono/monocypher-ed25519.o
test: run-crypt
check: check-crypt
.PHONY: run-crypt check-crypt crypt-size
run-crypt: build/test_crypt
	./build/test_crypt
check-crypt:
	$(CC) $(CFLAGS) -Icrypt $(MONO_INC) -fsyntax-only $(CRY)
build/mono/%.o: $(MONO_DIR)/%.c | build
	@mkdir -p $(dir $@)
	$(CC) -std=c99 -O2 $(MONO_INC) -c $< -o $@
build/mono/%.o: $(MONO_DIR)/optional/%.c | build
	@mkdir -p $(dir $@)
	$(CC) -std=c99 -O2 $(MONO_INC) -c $< -o $@
build/test_crypt: $(CRY) crypt/crypt.h test/test_crypt.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Icrypt $(MONO_INC) $(filter %.c %.o,$^) -o $@
# flash bytes at the fork's H7 flags (-O2), objects only: a partial link
# keeps the sections the crypt_ calls reach and drops the rest of Monocypher
CRY_API = crypt_wipe crypt_sha512 crypt_hmac_sha512 crypt_pbkdf2_sha512 crypt_hkdf_sha512 crypt_chacha20 crypt_poly1305 crypt_seal crypt_open crypt_master crypt_subkey crypt_sub_label crypt_key_id
crypt-size: | build
	@mkdir -p build/m7
	$(M7) -O2 -std=c11 -Wall -Wextra -Werror -Icrypt $(MONO_INC) -c $(CRY) -o build/m7/crypt.o
	$(M7) -O2 -std=c99 $(MONO_INC) -c $(MONO_DIR)/monocypher.c -o build/m7/mono.o
	$(M7) -O2 -std=c99 $(MONO_INC) -c $(MONO_DIR)/optional/monocypher-ed25519.c -o build/m7/mono_ed.o
	arm-none-eabi-ld -r --gc-sections $(addprefix -u ,$(CRY_API)) build/m7/crypt.o build/m7/mono.o build/m7/mono_ed.o -o build/m7/crypt_all.o
	arm-none-eabi-size build/m7/crypt.o build/m7/crypt_all.o
	@cat build/m7/crypt.su build/m7/mono.su build/m7/mono_ed.su | sort -k2 -n -r | head -3

# cryptdata (crypt-data): the sealed data frame, its replay window, APRS-style
# and chat, over crypt, keyslot, rng and packet's AX.25 frame
CDT      = cryptdata/cryptdata.c
test: run-cryptdata
check: check-cryptdata
.PHONY: run-cryptdata check-cryptdata
run-cryptdata: build/test_cryptdata
	./build/test_cryptdata
check-cryptdata:
	$(CC) $(CFLAGS) -Icryptdata -Icrypt -Ikeyslot -Irng -fsyntax-only $(CDT)
build/test_cryptdata: $(CDT) cryptdata/cryptdata.h keyslot/keyslot.c keyslot/keyslot.h rng/rng.c rng/rng.h packet/ax25.c packet/ax25.h $(CRY) crypt/crypt.h test/test_cryptdata.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Icryptdata -Icrypt -Ikeyslot -Irng $(MONO_INC) $(filter %.c %.o,$^) -o $@

# cryptlink (crypt-glue): the radio's side of sealed data, over cryptdata
CLK      = cryptlink/cryptlink.c
test: run-cryptlink
check: check-cryptlink
.PHONY: run-cryptlink check-cryptlink
run-cryptlink: build/test_cryptlink
	./build/test_cryptlink
check-cryptlink:
	$(CC) $(CFLAGS) -Icryptlink -Icryptdata -Icrypt -Ikeyslot -Irng -Ipacket -fsyntax-only $(CLK)
build/test_cryptlink: $(CLK) cryptlink/cryptlink.h $(CDT) cryptdata/cryptdata.h keyslot/keyslot.c keyslot/keyslot.h rng/rng.c rng/rng.h packet/ax25.c packet/ax25.h $(CRY) crypt/crypt.h test/test_cryptlink.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Icryptlink -Icryptdata -Icrypt -Ikeyslot -Irng -Ipacket $(MONO_INC) $(filter %.c %.o,$^) -o $@

# settings-time: every row docs/settings-app.md §1 lists is in the settings table and no UHSDR menu entry is
# left for one (tools/settings-rows-check.py); its negative: a copy of the table with the Time rows out must fail.
# menu-out-fix-8: and a flag bit written (1u << 15), and a row for a HELD scale bit.
check: check-rows
.PHONY: check-rows
check-rows: | build
	$(if $(wildcard ../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c),bash -o pipefail -c 'python3 -I ../tools/settings-rows-check.py | tail -1',@echo "rows check: skipped, no ../uhsdr")
	$(if $(wildcard ../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c),grep -v '"Time: ' settings/settings.c > build/rows-neg-table.c && ! python3 -I ../tools/settings-rows-check.py --table build/rows-neg-table.c >/dev/null && echo "rows check negative: fails with the Time rows out")
	$(if $(wildcard ../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c),{ cat ../uhsdr/mchf-eclipse/hardware/uhsdr_board.h; echo '#define FLAGS1_ROWS_NEG (1u << 15)'; } > build/rows-neg-board.h && python3 -I ../tools/settings-rows-check.py --board build/rows-neg-board.h | grep -q 'flag bit FLAGS1_ROWS_NEG: not a row' && echo "rows check negative: fails with a bit written (1u << 15)")
	$(if $(wildcard ../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c),{ cat ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c; echo 'case 0: return (ts.flags2 & FLAGS2_HIGH_BAND_BIAS_REDUCE) != 0;'; } > build/rows-neg-glue.c && python3 -I ../tools/settings-rows-check.py --glue build/rows-neg-glue.c | grep -q 'FLAGS2_HIGH_BAND_BIAS_REDUCE is HELD but has a row' && echo "rows check negative: fails with a row for a HELD scale bit")
	$(if $(wildcard ../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c),grep -v '^#define[[:space:]]*FLAGS1_SAM_ENABLE[[:space:]]' ../uhsdr/mchf-eclipse/hardware/uhsdr_board.h > build/rows-neg-board2.h && python3 -I ../tools/settings-rows-check.py --board build/rows-neg-board2.h | grep -q 'flag list rows: FLAGS1_SAM_ENABLE is not defined' && echo "rows check negative: fails with a listed bit no longer defined")
	$(if $(wildcard ../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c),grep -v 'PA_CW_BIAS' ../development/hidden-settings.md > build/rows-neg-hidden.md && python3 -I ../tools/settings-rows-check.py --hidden build/rows-neg-hidden.md | grep -q 'NOT_READ: PA_CW_BIAS has no line' && echo "rows check negative: fails with a hidden entry missing from development/hidden-settings.md")
	$(if $(wildcard ../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c),{ cat ../development/hidden-settings.md; echo 'A row: `VSWR_PROTECTION_THRESHOLD`'; } > build/rows-neg-hidden2.md && python3 -I ../tools/settings-rows-check.py --hidden build/rows-neg-hidden2.md | grep -q 'names VSWR_PROTECTION_THRESHOLD' && echo "rows check negative: fails with a row's field named in development/hidden-settings.md")

# hop (hop-crypt): pattern, cells and the TX check per dwell, over crypt, rfpath and
# txpolicy. Its own lines, so test and check gain it without touching their lists.
HOP      = hop/hop.c
test: run-hop
check: check-hop
.PHONY: run-hop check-hop
run-hop: build/test_hop
	./build/test_hop
check-hop:
	$(CC) $(CFLAGS) -Ihop -Icrypt -fsyntax-only $(HOP)
build/test_hop: $(HOP) hop/hop.h $(TXSW) $(CRY) crypt/crypt.h $(TXP) $(EXP) $(RFP) $(RX4) $(TXPR) test/test_hop.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Ihop -Icrypt $(MONO_INC) $(filter %.c %.o,$^) -o $@

# hopsync (hop-sync): the time base, sync bursts, the hold and parking, over hop,
# crypt and packet's AX.25. Its own lines, so test and check gain it.
HSY      = hop/hopsync.c
test: run-hopsync
check: check-hopsync
.PHONY: run-hopsync check-hopsync
run-hopsync: build/test_hopsync
	./build/test_hopsync
check-hopsync:
	$(CC) $(CFLAGS) -Ihop -Icrypt -fsyntax-only $(HSY)
build/test_hopsync: $(HSY) hop/hopsync.h $(HOP) hop/hop.h $(TXSW) $(CRY) crypt/crypt.h packet/ax25.c packet/ax25.h $(TXP) $(EXP) $(RFP) $(RX4) $(TXPR) test/test_hopsync.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Ihop -Icrypt $(MONO_INC) $(filter %.c %.o,$^) -o $@

# hoprun (hop-glue): the runner the fork's hop glue ticks: slot, channel, edge, mute, retune
HRN      = hop/hoprun.c
test: run-hoprun
check: check-hoprun
.PHONY: run-hoprun check-hoprun
run-hoprun: build/test_hoprun
	./build/test_hoprun
check-hoprun:
	$(CC) $(CFLAGS) -Ihop -Icrypt -fsyntax-only $(HRN)
build/test_hoprun: $(HRN) hop/hoprun.h $(HSY) hop/hopsync.h $(HOP) hop/hop.h $(TXSW) $(CRY) crypt/crypt.h packet/ax25.c packet/ax25.h $(TXP) $(EXP) $(RFP) $(RX4) $(TXPR) test/test_hoprun.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Ihop -Icrypt $(MONO_INC) $(filter %.c %.o,$^) -o $@

# keyscreen: the radio's Keys screen (slots, the entry page, PBKDF2 in slices)
KSC      = keyscreen/keyscreen.c
test: run-keyscreen
check: check-keyscreen
.PHONY: run-keyscreen check-keyscreen
run-keyscreen: build/test_keyscreen
	./build/test_keyscreen
check-keyscreen:
	$(CC) $(CFLAGS) -Ikeyscreen -Ikeyslot -Icrypt -fsyntax-only $(KSC)
build/test_keyscreen: $(KSC) keyscreen/keyscreen.h keyslot/keyslot.c keyslot/keyslot.h $(CRY) crypt/crypt.h $(UIA) test/test_keyscreen.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Ikeyscreen -Ikeyslot -Icrypt $(MONO_INC) $(filter %.c %.o,$^) -o $@

# keyslot (hop-crypt job 2): the four key slots over the store's key records
KSL      = keyslot/keyslot.c
test: run-keyslot
check: check-keyslot
.PHONY: run-keyslot check-keyslot
run-keyslot: build/test_keyslot
	./build/test_keyslot
check-keyslot:
	$(CC) $(CFLAGS) -Ikeyslot -Icrypt -fsyntax-only $(KSL)
build/test_keyslot: $(KSL) keyslot/keyslot.h $(CRY) crypt/crypt.h test/test_keyslot.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Ikeyslot -Icrypt $(MONO_INC) $(filter %.c %.o,$^) -o $@
# keyer (voice keyer job 1): clips in a RAM buffer, 8 kHz IMA ADPCM, the send and loop states
KYR      = keyer/keyer.c
test: run-keyer
check: check-keyer
.PHONY: run-keyer check-keyer
run-keyer: build/test_keyer
	./build/test_keyer
check-keyer:
	$(CC) $(CFLAGS) -Ikeyer -fsyntax-only $(KYR) keyer/keyer_up.c keyer/keyer_down.c
	! grep -L 'SPDX-License-Identifier' keyer/*.[ch] test/test_keyer.c test/test_keyer_glue.c | grep .
build/test_keyer: $(KYR) keyer/keyer.h test/test_keyer.c | build
	$(CC) $(CFLAGS) -Ikeyer $(filter %.c,$^) -o $@ -lm
# keyer-tx: the TX glue (pmr171_keyer_glue.c) over the real TX policy, and the 8 to 48 kHz interpolator
KEYERG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_keyer_glue.c
KEYERG_T = $(if $(wildcard $(KEYERG_SRC)),build/test_keyer_glue)
UIAG_SRC ?= $(dir $(KEYERG_SRC))pmr171_uiapps_glue.c
test: run-keyer-glue
.PHONY: run-keyer-glue
run-keyer-glue: $(KEYERG_T)
	$(if $(KEYERG_T),timeout 300 ./build/test_keyer_glue,@echo "keyer glue: skipped, no $(KEYERG_SRC)")
build/test_keyer_glue: test/test_keyer_glue.c $(wildcard test/keyerglue_stub/*.h) $(KEYERG_SRC) $(wildcard $(UIAG_SRC)) $(dir $(KEYERG_SRC))pmr171_keyer_glue.h $(KYR) keyer/keyer_up.c keyer/keyer_down.c keyer/keyer.h keyer/keyer_up.h keyer/keyer_down.h $(TXP) test/pttkey.h $(KEYUP) | build
	cp $(KEYERG_SRC) build/keyerg_src.c
	$(if $(wildcard $(UIAG_SRC)),awk '/^static void ka_(stop_all|leave)\(void\)/{p=1} p{print} p&&/^}/{p=0}' $(UIAG_SRC) > build/keyer_leave_src.c)
	$(if $(wildcard $(UIAG_SRC)),awk '/^bool Pmr171UiApps_Key[^A-Za-z_]/{p=1} p{print} p&&/^}/{p=0}' $(UIAG_SRC) > build/keyer_key_src.txt)
	$(CC) $(CFLAGS) $(KEYUP_D) -DKEYER_GLUE_HOST -Itest/keyerglue_stub -Ikeyer -I$(dir $(KEYERG_SRC)) -DGLUE_SRC='"$(abspath build/keyerg_src.c)"' $(if $(wildcard $(UIAG_SRC)),-DLEAVE_SRC='"$(abspath build/keyer_leave_src.c)"' -DKEY_SRC='"$(abspath build/keyer_key_src.txt)"') test/test_keyer_glue.c $(KYR) keyer/keyer_up.c keyer/keyer_down.c $(TXP) -o $@ -lm
# keymsg (keys-screen): KEY_LIST, KEY_SET, KEY_CLEAR answered over keyslot
KMS      = keyslot/keymsg.c
test: run-keymsg
check: check-keymsg
.PHONY: run-keymsg check-keymsg
run-keymsg: build/test_keymsg
	./build/test_keymsg
check-keymsg:
	$(CC) $(CFLAGS) -Ikeyslot -Icrypt -fsyntax-only $(KMS)
build/test_keymsg: $(KMS) keyslot/keymsg.h $(KSL) keyslot/keyslot.h oproto/oproto.c oproto/oproto.h $(CRY) crypt/crypt.h test/test_keymsg.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Ikeyslot -Icrypt $(MONO_INC) $(filter %.c %.o,$^) -o $@

# rng (hop-crypt job 2): the H743's RNG behind a port, and the sealed sessions
RNGS     = rng/rng.c
test: run-rng
check: check-rng
.PHONY: run-rng check-rng
run-rng: build/test_rng
	./build/test_rng
check-rng:
	$(CC) $(CFLAGS) -Irng -fsyntax-only $(RNGS)
build/test_rng: $(RNGS) rng/rng.h test/test_rng.c | build
	$(CC) $(CFLAGS) -Irng $(filter %.c,$^) -o $@

clean:
	rm -rf build
build/test_spidma: spidma/spidma.c test/test_spidma.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_scrhold: scrhold/scrhold.c test/test_scrhold.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_uitime: uitime/uitime.h test/test_uitime.c | build
	$(CC) $(CFLAGS) test/test_uitime.c -o $@
build/test_cpuload: cpuload/cpuload.h test/test_cpuload.c | build
	$(CC) $(CFLAGS) test/test_cpuload.c -o $@

build/test_filtsel: filtsel/filtsel.h test/test_filtsel.c | build
	$(CC) $(CFLAGS) test/test_filtsel.c -o $@

build/test_rxpanel: $(RXP) test/test_rxpanel.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_cwpanel: $(RXP) test/test_cwpanel.c | build
	$(CC) $(CFLAGS) $^ -o $@
# the scan engine and the memory mapping on the M7 at -Os, and the engine's state
scan-size: | build
	printf '#include "scan.h"\nstruct scan sc_state;\n' > build/sc_ram.c
	for f in $(SCN) $(MMP) build/sc_ram.c; do arm-none-eabi-gcc -std=c11 -Os -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard \
	  -ffunction-sections -fdata-sections -Wall -Wextra -Werror -Iscan -Imemmap -Ichannel -Ioproto -Icat -Ichanui -c $$f -o build/$$(basename $$f .c).arm.o || exit 1; done
	arm-none-eabi-size -t build/scan.arm.o build/memmap.arm.o build/sc_ram.arm.o
build/test_scan: $(SCN) test/test_scan.c | build
	$(CC) $(CFLAGS) $^ -o $@
# copied first, so its quoted includes find the stubs and not the fork's own headers
build/test_fault: test/test_fault.c $(wildcard test/fault_stub/*.h) fwwriter/startcount.h fwwriter/keepram.h $(FAULT_SRC) | build
	cp $(FAULT_SRC) build/fault_src.c
	$(CC) $(CFLAGS) -Itest/fault_stub -Ifwwriter -I$(dir $(FAULT_SRC)) -DFAULT_SRC='"$(abspath build/fault_src.c)"' test/test_fault.c -o $@

build/test_chan_glue: test/test_chan_glue.c $(wildcard test/glue_stub/*.h) $(GLUE_SRC) $(FWUG_UI) uikeys/alertline.h $(CHS) $(CAL) settings/settings.c | build
	cp $(GLUE_SRC) build/glue_src.c
	awk '/^static void UiDriver_StoreNote\(/{p=1} p{print} p&&/^}/{exit}' $(FWUG_UI) > build/glue_note.c
	$(CC) $(CFLAGS) -Wno-int-to-pointer-cast -Itest/glue_stub -Isettings -I$(dir $(GLUE_SRC)) -DGLUE_SRC='"$(abspath build/glue_src.c)"' -DNOTESRC='"$(abspath build/glue_note.c)"' test/test_chan_glue.c $(CHS) $(CAL) settings/settings.c -o $@

build/test_chanstore: $(CHS) $(CAL) test/test_chanstore.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_chs2: $(CHS) $(CAL) test/test_chs2.c | build
	$(CC) $(CFLAGS) $^ -o $@

CSG = ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_chansets_glue.c
build/test_chansets: $(CST) $(TXP) channel/channel_manager.c test/test_chansets.c test/glue_cut.awk $(CSG) | build
	awk -f test/glue_cut.awk -v re='^unsigned Pmr171Chan_OldSets[(]' $(CSG) > build/chansets_glue.c
	@test -s build/chansets_glue.c || { echo "chansets: the glue's clear not found"; exit 1; }
	$(CC) $(CFLAGS) -DCSG_C='"$(abspath build/chansets_glue.c)"' $(filter-out test/glue_cut.awk $(CSG),$^) -o $@

build/test_memmap: $(MMP) $(CUI) $(WCN) channel/channel_manager.c $(OPR) test/test_memmap.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_chanui: $(CUI) $(WCN) $(MMP) channel/channel_manager.c $(OPR) test/test_chanui.c | build
	$(CC) $(CFLAGS) -Wl,--wrap=wc_bits $^ -o $@
build/test_cwtext: $(CWT) test/test_cwtext.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_acall: acall/acall.c $(CWT) test/test_acall.c | build
	$(CC) $(CFLAGS) $^ -o $@
build/test_usbkbd: $(UKB_T) keys/usbkbd.c keys/usbkbd.h test/test_usbkbd.c ../app/link/src/hub.rs $(wildcard $(dir $(PTTS_SRC))pmr171_*ui*.c $(dir $(PTTS_SRC))pmr171_keys_glue.c) | build
	$(CC) $(CFLAGS) -DGLUE_DIR='"$(abspath $(dir $(PTTS_SRC)))"' -DHUB_RS='"$(abspath ../app/link/src/hub.rs)"' -Ikeyscreen -Ikeyslot -Icrypt $(MONO_INC) $(filter %.c %.o,$(filter-out %_glue.c %_ui.c,$^)) -o $@
build/test_kbdask: $(UKB_T) keys/usbkbd.c keys/usbkbd.h test/test_kbdask.c $(foreach g,usbkbd keys uikeys uiapps oproto,$(UKA_D)/pmr171_$(g)_glue.c) $(UKA_D)/pmr171_keys_glue.h opctl/opctl.h | build
	sed '/^#include/d;/^extern USBH/d' $(UKA_D)/pmr171_usbkbd_glue.c > build/kbdask_kbd.c
	awk '/^static unsigned key_screen[(]/{k=1} k{print} k&&/^}/{k=0} /^static keys_state_t km_state;/{p=1} /^(void Pmr171Keys_Init|int Pmr171Keys_MenuHeldAtStart|static uint32_t swd_key)[(]/{s=1} p&&!s{print} s&&/^}/{s=0} /^uint32_t Pmr171Keys_Scan/{q=1} q&&/^}/{exit}' $(UKA_D)/pmr171_keys_glue.c > build/kbdask_scan.c
	awk '/^static struct [{] uint8_t key, is_long;/{p=1} p{print} /^void Pmr171UiKeys_LinkForget/{q=1} q&&/^}/{exit}' $(UKA_D)/pmr171_uikeys_glue.c > build/kbdask_queue.c
	awk '/^void Pmr171Keys_LinkForget[(]/{p=1} p{print} p&&/^}/{p=0} /const int32_t lt = Pmr171Oproto_LinkTurn/{q=1; print "static void turn_pass(int32_t d) {"} q{print} q&&/km_link_steps [+]= l;/{print "}"; exit}' $(UKA_D)/pmr171_keys_glue.c > build/kbdask_forget.c
	awk '/^    while [(]qt != qh[)]/{p=1} p{print} /Pmr171Oproto_Asking[(][)] &&/{q=1} q&&/^#endif/{exit}' $(UKA_D)/pmr171_uikeys_glue.c > build/kbdask_loop.c
	awk '/^int Pmr171Oproto_PanelKey[(]int allow[)]/{p=1} p{print} p&&/^}/{exit}' $(UKA_D)/pmr171_oproto_glue.c > build/kbdask_panelkey.c
	awk '/^bool Pmr171UiApps_(Up|Question)[(]void[)]/{print} /^bool Pmr171UiApps_TextOpen[(]void[)]/{p=1} p{print} p&&/^}/{exit}' $(UKA_D)/pmr171_uiapps_glue.c > build/kbdask_text.c
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-parameter -I$(UKA_D) -Iopctl -Ikeyscreen -Ikeyslot -Icrypt $(MONO_INC) -DKA_KBD='"$(abspath build/kbdask_kbd.c)"' -DKA_SCAN='"$(abspath build/kbdask_scan.c)"' -DKA_QUEUE='"$(abspath build/kbdask_queue.c)"' -DKA_LOOP='"$(abspath build/kbdask_loop.c)"' -DKA_FORGET='"$(abspath build/kbdask_forget.c)"' -DKA_PANELKEY='"$(abspath build/kbdask_panelkey.c)"' -DKA_TEXT='"$(abspath build/kbdask_text.c)"' $(filter %.c %.o,$(filter-out %_glue.c,$^)) -o $@
build/test_t9: $(T9) cwtext/ita2.c test/test_t9.c | build
	$(CC) $(CFLAGS) $^ -o $@
# typed CW and the ITA2 encoder on the M7 at -Os, and one sender's state
cwtext-size: | build
	printf '#include "cwtext.h"\nstruct cwt_sender cw_state;\n' > build/cw_ram.c
	for f in $(CWT) build/cw_ram.c; do arm-none-eabi-gcc -std=c11 -Os -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard \
	  -ffunction-sections -fdata-sections -Wall -Wextra -Werror -Icwtext -c $$f -o build/$$(basename $$f .c).arm.o || exit 1; done
	arm-none-eabi-size -t build/cwtext.arm.o build/ita2.arm.o build/cw_ram.arm.o

build/test_meters_glue: test/test_meters_glue.c $(wildcard test/mtrglue_stub/*.h) $(MTRG_SRC) $(TXPRG_SRC) $(MTR) $(TXPR) $(RXV) tuner/tuner.h | build
	cp $(MTRG_SRC) build/mtrg_src.c
	cp $(TXPRG_SRC) build/txprg_src.c
	$(CC) $(CFLAGS) -Itest/mtrglue_stub -I$(dir $(MTRG_SRC)) -Ituner -DMTRG_SRC='"$(abspath build/mtrg_src.c)"' -DTXPRG_SRC='"$(abspath build/txprg_src.c)"' -Iwattset test/test_meters_glue.c $(MTR) $(TXPR) $(RXV) -o $@ -lm
build/test_txp_glue: test/test_txp_glue.c $(wildcard test/txpglue_stub/*.h) $(TXPG_SRC) $(TXP) $(TXSW) $(EXP) $(RFP) $(BRD) | build
	cp $(TXPG_SRC) build/txpg_src.c
	$(CC) $(CFLAGS) -Itest/txpglue_stub -I$(dir $(TXPG_SRC)) -DGLUE_SRC='"$(abspath build/txpg_src.c)"' test/test_txp_glue.c $(TXP) $(TXSW) $(EXP) $(RFP) $(BRD) -o $@

build/test_vox_glue: build/tx_source.h build/audio_bits.h test/test_vox_glue.c $(wildcard test/voxglue_stub/*.h) $(VOXG_SRC) $(USBA_SRC) $(VOX) $(BPL) $(OPG_SRC) $(OPR) $(dir $(VOXG_SRC))pmr171_uiapps_glue.c | build
	cp $(VOXG_SRC) build/voxg_src.c
	cp $(USBA_SRC) build/voxg_usb.c
	awk '/^static (void vox_stop|bool link_stop)\(/{p=1} p{print} p&&/^}/{p=0} /^static void on_msg\(/{q=1} q{print} q&&/^    switch/{print "    default: (void)now; break;\n    }\n}"; exit}' $(OPG_SRC) > build/voxg_on.c
	grep -A1 'if (e == ST_R_VOX ' $(dir $(VOXG_SRC))pmr171_uiapps_glue.c > build/voxg_row.c
	$(CC) $(CFLAGS) -I. -DTX_SOURCE_H='"$(abspath build/tx_source.h)"' -Itest/voxglue_stub -I$(dir $(VOXG_SRC)) -DGLUE_SRC='"$(abspath build/voxg_src.c)"' -DUSB_SRC='"$(abspath build/voxg_usb.c)"' -DOPON_SRC='"$(abspath build/voxg_on.c)"' -DROW_SRC='"$(abspath build/voxg_row.c)"' test/test_vox_glue.c $(VOX) $(BPL) $(OPR) -o $@
build/test_lmsnr: test/test_lmsnr.c test/nb_stub/arm_math.h $(LMSNR_SRC) $(dir $(NB_SRC))pmr171_lmsnr.h | build
	$(CC) $(CFLAGS) -Itest/nb_stub -I$(dir $(NB_SRC)) test/test_lmsnr.c $(LMSNR_SRC) -lm -o $@
build/test_notch: test/test_notch.c test/nb_stub/arm_math.h $(NOTCH_SRC) $(dir $(NB_SRC))pmr171_notch.h | build
	$(CC) $(CFLAGS) -Itest/nb_stub -I$(dir $(NB_SRC)) test/test_notch.c $(NOTCH_SRC) -lm -o $@
build/test_nb: test/test_nb.c test/nb_stub/arm_math.h $(NB_SRC) $(dir $(NB_SRC))pmr171_nb.h | build
	$(CC) $(CFLAGS) -Itest/nb_stub -I$(dir $(NB_SRC)) test/test_nb.c $(NB_SRC) -lm -o $@
build/test_vox_glue_rx: build/tx_source.h build/audio_bits.h test/test_vox_glue.c $(wildcard test/voxglue_stub/*.h) $(VOXG_SRC) $(USBA_SRC) $(VOX) $(BPL) | build
	cp $(VOXG_SRC) build/voxg_src_rx.c
	cp $(USBA_SRC) build/voxg_usb_rx.c
	$(CC) $(CFLAGS) -I. -DTX_SOURCE_H='"$(abspath build/tx_source.h)"' -DPMR171_RX_ONLY -Itest/voxglue_stub -I$(dir $(VOXG_SRC)) -DGLUE_SRC='"$(abspath build/voxg_src_rx.c)"' -DUSB_SRC='"$(abspath build/voxg_usb_rx.c)"' test/test_vox_glue.c $(VOX) $(BPL) -o $@
build/test_aprs_glue: test/test_aprs_glue.c $(wildcard test/aprsglue_stub/*.h) $(APRSG_SRC) $(APRSG_LIB) test/pttkey.h $(KEYUP) | build
	cp $(APRSG_SRC) build/aprsg_src.c
	awk -f test/glue_cut.awk -v re='^static uint32_t env_tot_ms[(]' $(APRSG_SRC) > build/aprsg_tot.c
	$(CC) $(CFLAGS) $(KEYUP_D) -DAPRS_GLUE_HOST -Itest/aprsglue_stub -I$(dir $(APRSG_SRC)) -DGLUE_SRC='"$(abspath build/aprsg_src.c)"' -DTOT_SRC='"$(abspath build/aprsg_tot.c)"' test/test_aprs_glue.c $(APRSG_LIB) -o $@ -lm
build/test_aprs_glue_rx: test/test_aprs_glue.c $(wildcard test/aprsglue_stub/*.h) $(APRSG_SRC) $(APRSG_LIB) test/pttkey.h $(KEYUP) | build
	cp $(APRSG_SRC) build/aprsg_src_rx.c
	awk -f test/glue_cut.awk -v re='^static uint32_t env_tot_ms[(]' $(APRSG_SRC) > build/aprsg_tot_rx.c
	$(CC) $(CFLAGS) $(KEYUP_D) -DAPRS_GLUE_HOST -DPMR171_RX_ONLY -Itest/aprsglue_stub -I$(dir $(APRSG_SRC)) -DGLUE_SRC='"$(abspath build/aprsg_src_rx.c)"' -DTOT_SRC='"$(abspath build/aprsg_tot_rx.c)"' test/test_aprs_glue.c $(APRSG_LIB) -o $@ -lm
build/test_send_glue: build/audio_bits.h build/tx_source.h test/test_send_glue.c test/ft8_air.h test/midnight.h test/wsprsend.h $(wildcard test/sendglue_stub/*.h) $(FT8G_SRC) $(JS8G_SRC) $(OPG_SRC) $(SENDG_LIB) $(FX_H) js8/js8_run.h test/pttkey.h $(KEYUP) | build
	cp $(FT8G_SRC) build/ft8g_src.c
	cp $(JS8G_SRC) build/js8g_src.c
	awk '/case OP_JS8_SEND:/{p=1;print;next} p&&/^    case OP_/{exit} p' $(OPG_SRC) > build/sendg_case.c
	sed -n '/^#ifdef PMR171_RX_ONLY/{N;/OP_CAPS/{N;N;N;p}}' $(OPG_SRC) > build/sendg_caps.h
	awk -f test/glue_cut.awk -v re='^static (void (wspr_(state|push_here|ctl|poll)|runs_gone)[(]|bool wspr_told_on;)' $(OPG_SRC) > build/sendg_wspr.c
	$(CC) $(CFLAGS) -I. $(KEYUP_D) -Wno-sign-compare -Ijs8 -DTX_SOURCE_H='"$(abspath build/tx_source.h)"' -Itest/sendglue_stub -Itxswitch -Itxrefuse -Itxpolicy -Itxprotect -I$(dir $(FT8G_SRC)) -DGLUE_SRC='"$(abspath build/js8g_src.c)"' -DJS8CASE='"$(abspath build/sendg_case.c)"' -DCAPS='"$(abspath build/sendg_caps.h)"' -DWSPRCUT='"$(abspath build/sendg_wspr.c)"' test/test_send_glue.c build/ft8g_src.c $(filter %.c %.o,$(SENDG_LIB)) -Wl,--wrap=js8_build -o $@ -lm
build/test_acall_glue: test/test_acall_glue.c $(wildcard test/acallglue_stub/*.h) $(AGL_SRC) acall/acall.c t9/t9.c t9/t9_words.c t9/t9_noen.c $(CWT) menuwalk/menuwalk.c settings/settings.c $(UIM) uikeys/uikeys.c txrefuse/txrefuse.c $(TXP) test/pttkey.h $(KEYUP) | build
	cp $(AGL_SRC) build/agl_src.c
	$(CC) $(CFLAGS) $(KEYUP_D) -Wno-sign-compare -Wno-format-truncation -Itest/acallglue_stub -Itest/cwglue_stub -Imenuwalk -I$(dir $(AGL_SRC)) -DAGL_SRC='"$(abspath build/agl_src.c)"' test/test_acall_glue.c acall/acall.c t9/t9.c t9/t9_words.c t9/t9_noen.c $(CWT) menuwalk/menuwalk.c settings/settings.c $(UIM) uikeys/uikeys.c txrefuse/txrefuse.c $(TXP) -o $@
build/test_cwtext_glue: test/test_cwtext_glue.c $(wildcard test/cwglue_stub/*.h) $(CWG_SRC) $(CWT) $(OPR) test/pttkey.h $(KEYUP) | build
	cp $(CWG_SRC) build/cwg_src.c
	$(CC) $(CFLAGS) $(KEYUP_D) -Itest/cwglue_stub -I$(dir $(CWG_SRC)) -DCWG_SRC='"$(abspath build/cwg_src.c)"' test/test_cwtext_glue.c $(CWT) -o $@
build/test_cwtext_glue_rx: test/test_cwtext_glue.c $(wildcard test/cwglue_stub/*.h) $(CWG_SRC) $(CWT) test/pttkey.h $(KEYUP) | build
	cp $(CWG_SRC) build/cwg_src_rx.c
	$(CC) $(CFLAGS) $(KEYUP_D) -DPMR171_RX_ONLY -Itest/cwglue_stub -I$(dir $(CWG_SRC)) -DCWG_SRC='"$(abspath build/cwg_src_rx.c)"' test/test_cwtext_glue.c $(CWT) -o $@
# review-362 M2: the real save under RESTART's; SAVE_FAILS_END takes #362's save_put with it, once merged
UICFG_SRC ?= $(dir $(UIDRV_SRC))ui_configuration.c
build/test_restart_save: test/test_restart_save.c test/glue_cut.awk $(UIDRV_SRC) $(UICFG_SRC) | build
	awk -f test/glue_cut.awk -v re='^(static uint16_t (UiWriteSettingEEPROM_(UInt16|UInt8x2|UInt32|Filter)(_Kept)?|UiWriteSettingsBandMode)[(]|static bool store_all,|#define SAVE_FAILS_END|(static bool|uint16_t) UiConfiguration_WriteConfigEntries[(]|uint16_t UiConfiguration_SaveEepromValues[(])' $(UICFG_SRC) > build/rsave_cfg.c
	awk -f test/glue_cut.awk -v re='^(static bool UiDriver_SaveConfiguration|bool UiDriver_SaveFor(Reset|Restart))[(]' $(UIDRV_SRC) > build/rsave_ui.c
	$(CC) $(CFLAGS) -DPMR171_BOARD -DCFGSAVE='"$(abspath build/rsave_cfg.c)"' -DUISAVE='"$(abspath build/rsave_ui.c)"' test/test_restart_save.c -o $@

build/test_restart_glue: test/test_restart_glue.c oproto/oprxaudio.c oproto/oprxaudio.h test/glue_cut.awk fwupdate/diaglink.c fwupdate/diaglink.h fwwriter/fwwriter.c oproto/oproto.c oproto/oproto.h $(OPG_SRC) $(UIDRV_SRC) | build
	awk -f test/glue_cut.awk -v re='^(static dl_(restart|hash)_t dl_|static uint8_t dl_(hash|restart)_port|static BANK2_CODE (void|bool) (diag_env|tune_up|diag_hash_poll)[(]|static void (restart_(get|poll)|streams_off)[(])' $(OPG_SRC) > build/restart_fns.c
	awk -f test/glue_cut.awk -v re='^bool UiDriver_SaveFor' $(UIDRV_SRC) > build/restart_save.c
	$(CC) $(CFLAGS) -DPMR171_BOARD -DPMR171_CAT -Ifwwriter -Iinclude -DGLUE='"$(abspath build/restart_fns.c)"' -DUISAVE='"$(abspath build/restart_save.c)"' \
	  test/test_restart_glue.c fwupdate/diaglink.c fwwriter/fwwriter.c oproto/oproto.c oproto/oprxaudio.c oproto/opiq.c -o $@

build/test_undercover: test/test_undercover.c $(OPG_SRC) $(dir $(OPG_SRC))pmr171_dec_glue.c $(foreach g,uiapps uikeys chanui keys,$(dir $(OPG_SRC))pmr171_$(g)_glue.c) uikeys/uikeys.h fwupdate/fwupdate.c fwupdate/fwupdate.h | build
	awk '/^static void (panel_poll|wefax_draw|sstv_draw)\(/{p=1} p{print} p&&/^}/{p=0}' $(OPG_SRC) $(dir $(OPG_SRC))pmr171_dec_glue.c > build/undercover_fns.c
	awk '/^static void uncover_from\(|^void Pmr171UiKeys_Yield\(/{p=1} p{print} p&&/^}/{p=0}' $(dir $(OPG_SRC))pmr171_uikeys_glue.c > build/undercover_ask.c
	awk '/^static void fu_page_draw\(void\)|^void Pmr171UiApps_(UpdateAsk|Restore|Redraw)\(void\)/{p=1} p{print} p&&/^}/{p=0}' $(dir $(OPG_SRC))pmr171_uiapps_glue.c >> build/undercover_ask.c
	awk '/^#define CHAN_KEYS/{print} /^static unsigned key_screen\(/{p=1} p{print} p&&/^}/{p=0}' $(dir $(OPG_SRC))pmr171_keys_glue.c >> build/undercover_ask.c
	sed -n 's/^    \(if (cui_dirty && ts.txrx_mode.*\)$$/static void list_tick(void) { \1 }/p' $(dir $(OPG_SRC))pmr171_chanui_glue.c >> build/undercover_ask.c
	sed -n '/^int Pmr171Oproto_Holds(/p' $(OPG_SRC) >> build/undercover_ask.c
	awk '/^int Pmr171Keys_Began\(/{p=1} p{print} p&&/^}/{p=0} /^    if \(km_state.active != km_active\)/{print "static void press_seen(uint32_t now) {"; q=1} q{print} q&&/^    }$$/{q=0; print "}"}' $(dir $(OPG_SRC))pmr171_keys_glue.c >> build/undercover_ask.c
	@for f in fu_page_draw Pmr171Oproto_Holds Pmr171Keys_Began press_seen uncover_from Pmr171UiKeys_Yield Pmr171UiApps_UpdateAsk Pmr171UiApps_Restore Pmr171UiApps_Redraw key_screen list_tick; do grep -q "$$f(" build/undercover_ask.c || { echo "undercover: $$f not found"; exit 1; }; done
	$(CC) $(CFLAGS) -Iuikeys -DFNS='"$(abspath build/undercover_fns.c)"' -DASK='"$(abspath build/undercover_ask.c)"' test/test_undercover.c fwupdate/fwupdate.c -o $@
build/test_setstate_glue: test/test_setstate_glue.c $(OPG_SRC) $(WSET) $(WTAB) $(PWRT) $(EXP) $(EEC) | build
	awk '/^static bool set_state\(/{p=1} p{print} p&&/^}/{exit}' $(OPG_SRC) > build/setstate_fn.c
	$(CC) $(CFLAGS) -Iwattset -Iwattstab -DSETSTATE='"$(abspath build/setstate_fn.c)"' test/test_setstate_glue.c $(WSET) $(WTAB) $(PWRT) $(EXP) $(EEC) -o $@ -lm
build/test_rmsteps_glue: test/test_rmsteps_glue.c $(RMG_SRC) $(TXPR) $(MTR) $(EXP) $(EEC) $(ATU) tuner/tuner.h $(TXP) | build
	awk '/^(uint8_t|bool) RadioManagement_(PowerStepSet|SetPowerStep|PowerStepTopIn|PowerStepTop|PowerStepShown|PowerStepUse|PowerStepDrive|PowerStep|PowerIsHigh|SetPowerLevel)\(/{p=1} p{print} p&&/^}/{p=0}' $(RMG_SRC) > build/rmsteps_fns.c
	grep -E '^#define[[:space:]]+(ALC_KNEE|SSB_GAIN_COMP|AM_GAIN_COMP|AM_CARRIER_LEVEL|AM_ALC_GAIN_CORRECTION)[[:space:]]' $(dir $(RMG_SRC))../audio/audio_driver.h > build/rmsteps_lvl.h
	$(CC) $(CFLAGS) -Ituner -DRMSTEPS='"$(abspath build/rmsteps_fns.c)"' -DTXLVL='"$(abspath build/rmsteps_lvl.h)"' test/test_rmsteps_glue.c $(TXPR) $(MTR) $(EXP) $(EEC) $(ATU) $(TXP) -o $@ -lm

build/hello_fns.c: $(OPG_SRC) | build
	awk '/^static uint32_t (caps2_now|link_caps)\(/{p=1} p{print} p&&/^}/{p=0} /^static const struct oproto_handlers handlers = /{print}' $(OPG_SRC) > $@
build/test_helloack_glue: test/test_helloack_glue.c build/hello_fns.c $(OPR) | build
	$(CC) $(CFLAGS) -DHELLOFNS='"$(abspath build/hello_fns.c)"' test/test_helloack_glue.c oproto/opiq.c $(OPR) -o $@
build/test_helloack_rx: test/test_helloack_glue.c build/hello_fns.c $(OPR) | build
	$(CC) $(CFLAGS) -DPMR171_RX_ONLY -Wno-unused-function -DHELLOFNS='"$(abspath build/hello_fns.c)"' test/test_helloack_glue.c oproto/opiq.c $(OPR) -o $@
build/test_vfoctl_glue: test/test_vfoctl_glue.c $(OPG_SRC) $(OPR) $(OPC) $(TXP) | build
	awk '/^static struct .* held_was;/{print} /^static (uint32_t keyup_hz|uint8_t tx_policy|void fill_held|void fill_state|void radio|int16_t vfo_steps|bool vfo_ctl)\(/{p=1} p{print} p&&/^}/{p=0}' $(OPG_SRC) > build/vfoctl_fns.c
	$(CC) $(CFLAGS) -DVFOCTL='"$(abspath build/vfoctl_fns.c)"' test/test_vfoctl_glue.c $(OPR) $(OPC) $(TXP) -o $@

# not named test_: compiled over an older build's own code by a script, so no dependency file, which tools/make-twice.sh asks of each test_
build/pwrold_b11 build/pwrold_t13 build/pwrold_t14 build/pwrold_t15: build/pwrold_%: test/test_pwr_b11.c test/pwr_old.sh Makefile | build
	CC_FLAGS='$(CFLAGS)' bash test/pwr_old.sh $* $(OLD_$*) $(or $(OLD_H_$*),$(OLD_$*)) $@ $(sort $(PWRT) $(TXPR) $(MTR) $(EXP) $(EEC) $(TXP) $(TXSW) $(BRD) $(ATU) $(CUI) $(MMP) channel/channel_manager.c $(OPR))

# watts-fix: the same harness with the TX protection's own hold, its tick's caps and the settings load's own lines
build/test_pwrcap_glue: test/test_pwrcap_glue.c build/test_pwrfloor_glue $(dir $(ECG_SRC))pmr171_txprotect_glue.c $(dir $(ECG_SRC))../ui/ui_configuration.c | build
	awk '/^(void|int) Pmr171TxProtect_(HoldStart|Stepped|LevelTakes|RestoreNow|LevelHeld)\(/{p=1} p{print} p&&(/^}/||/^[^ ].*; }$$/){p=0}' $(dir $(ECG_SRC))pmr171_txprotect_glue.c > build/pwrcap_fns.c
	awk '/const uint8_t cap_was = level_cap;/{p=1} /^    if \(out.unkey\)/{exit} p' $(dir $(ECG_SRC))pmr171_txprotect_glue.c > build/pwrcap_tick.c
	{ awk '/^    UiConfiguration_ReadConfigEntries\(load_eeprom_defaults/{p=1} p{print} p&&/ApplyAnswer/{exit}' $(dir $(ECG_SRC))../ui/ui_configuration.c; echo '#endif'; } > build/pwrcap_load.c
	$(CC) $(CFLAGS) -Ituner -Iwattset -Iwattstab -Ioproto -DWFLOOR_FNS='"$(abspath build/wfloor_fns.c)"' -DRMSTEPS='"$(abspath build/wfloor_rm.c)"' -DTUNFNS='"$(abspath build/wfloor_tun.c)"' -DCAT28='"$(abspath build/wfloor_cat.c)"' -DTXDIAL='"$(abspath build/wfloor_dial.c)"' -DPROT_FNS='"$(abspath build/pwrcap_fns.c)"' -DPROT_TICK='"$(abspath build/pwrcap_tick.c)"' -DSTORE_LOAD='"$(abspath build/pwrcap_load.c)"' test/test_pwrcap_glue.c build/wfloor_catd.c $(WSET) $(WTAB) $(PWRT) $(TXPR) $(MTR) $(EXP) $(EEC) $(TXP) $(TXSW) $(BRD) $(ATU) -o $@ -lm

build/test_pwrfloor_glue: test/test_pwrfloor_glue.c $(ECG_SRC) $(CATG_SRC) cat/cat_dispatch.c $(RMG_SRC) $(TUNG_SRC) $(WSET) $(WTAB) $(PWRT) $(TXPR) $(MTR) $(EXP) $(EEC) $(TXP) $(TXSW) $(BRD) $(ATU) tuner/tuner.h | build
	awk '/^static struct (send_pwr|car_pwr) /{print} /^(static )?(int|dwin_level_t|const dwin_row_t \*|uint16_t|pwrtab_kind_t|wattset_in_t|wattset_show_t|pwrtab_tab_t|const pwrtab_model_t \*|void|bool|const char \*|uint8_t|uint32_t|float) ?(car_on|car_own|car_step|tx_form|form_dw|form_built|send_form|pwr_store_model|pwr_use|watts_in|dial_read|stop_taken|chip_step_dw|chip_top_dw|win_steady|win_level|win_supply|on_air|win_row|win_guard|win_dw|vu_shift|vu_put|vu_set_dw|vu_step_dw|vu_keyed_dw|keyed_dw|key_factor|tx_kind|floor_dw|pwr_set_at|tx_factor|wset_in|pwr_form|own_level|step_under|step_under_win|pwr_w_check|cap_step|Pmr171EepromCal_(DwStep|HeldBy|HeldWord|HeldStep|SweepDw|VuDw|VuOver|PwrSetDw|VuRaised|MoveFactor|WindowRead|WindowStep|WindowOn|WattsRead|PwrRead|WattsHere|ChanByte|LinkDw|NoWatts|ByWatts|StepWatts|PwrNext|PwrShow|PwrText|FreshW|ChanTurn|ChanText|RemotePwrW|PctOn|PutForm|StoreLevel|PwrPointSaved|PutChan|ChanWatts|FormLess|PwrWFloor|PwrWTune|KeyedDw|HfFactor|CarrierW|StepDw|PwrWBuilt|PwrWOn|TxFactor|PwrStoreRead|StepForm|SetPwrW|PwrWHoldRefused|PwrWBad|PwrTableBad|PwrWNote|PwrUnmeasuredStep|SendGives|SendStart|SendEnd|SendCut|OutGives|OutStart|OutEnd))\(/{p=1} p{print} p&&/^}/{p=0}' $(ECG_SRC) > build/wfloor_fns.c
	awk '/^(uint8_t|bool|void) RadioManagement_(TuneMove|WindowDrive|PowerStepSet|SetPowerStep|PowerStepTopIn|PowerStepTop|PowerStepUse|PowerStepDrive|SetPowerLevel)\(/{p=1} p{print} p&&/^}/{p=0}' $(RMG_SRC) > build/wfloor_rm.c
	awk '/^#else/&&n{exit} /^(static )?(uint8_t|const char \*) ?\*?(range_now|tune_step_at|floor_at|floor_on|level_for|tune_over|keyup_step|sweep_step|Pmr171Tuner_PowerFloor|Pmr171Tuner_SweepStep|Pmr171Tuner_SweepMost)\([^;]*$$|^(static )?uint(8|16)_t (floor_on|Pmr171Tuner_PowerFloor|Pmr171Tuner_TuneFloor|Pmr171Tuner_ReadStep)\(/{p=1;n++} p{print} p&&(/^}/||/^[^ ].*; }$$/){p=0}' $(TUNG_SRC) > build/wfloor_tun.c
	awk '/^    case CAT_POWER_LEVEL:/{p=1} /^    case CAT_SPAN:/{exit} p' $(CATG_SRC) > build/wfloor_cat.c
	awk '/^uint32_t RadioManagement_GetTXDialFrequency\(\)/{p=1} p{print} p&&/^}/{exit}' $(RMG_SRC) | sed '1s/.*/static uint32_t split_dial(void)/' > build/wfloor_dial.c
	@test "$$(grep -c is_splitmode build/wfloor_dial.c)" = 1 || { echo "pwrfloor: the TX dial's function not found"; exit 1; }
	{ echo '#include "cat_dispatch.h"'; awk '/^static .*clampi\(/||/^uint8_t cat_power_(scale|percent|step)\(/{p=1} p{print} p&&/^}/{p=0}' cat/cat_dispatch.c; } > build/wfloor_catd.c
	$(CC) $(CFLAGS) -Ituner -Iwattset -Iwattstab -Ioproto -DWFLOOR_FNS='"$(abspath build/wfloor_fns.c)"' -DRMSTEPS='"$(abspath build/wfloor_rm.c)"' -DTUNFNS='"$(abspath build/wfloor_tun.c)"' -DCAT28='"$(abspath build/wfloor_cat.c)"' -DTXDIAL='"$(abspath build/wfloor_dial.c)"' test/test_pwrfloor_glue.c build/wfloor_catd.c $(WSET) $(WTAB) $(PWRT) $(TXPR) $(MTR) $(EXP) $(EEC) $(TXP) $(TXSW) $(BRD) $(ATU) -o $@ -lm

# fix-406: the start-up's import and TX load, cut out of the fork's file
build/test_cplload_glue: test/test_cplload_glue.c $(ECG_SRC) $(ECG_SRC:.c=.h) $(EXP) $(EEC) $(TXSW) | build
	awk '/^static uint(8|16)_t pmr171_cpl_/{print} /^(int|uint8_t|void)( __attribute__\(\(noinline\)\))? Pmr171EepromCal_(Loaded|LoadTx|CouplingFactor|CouplingHeld|Import)\(/{p=1} p{print} p&&/^}/{p=0}' $(ECG_SRC) > build/cplload_fns.c
	$(CC) $(CFLAGS) -I$(dir $(ECG_SRC)) -DCPLLOAD_FNS='"$(abspath build/cplload_fns.c)"' test/test_cplload_glue.c $(EXP) $(EEC) $(TXSW) -o $@ -lm

RFG_UK = $(dir $(OPG_SRC))pmr171_uikeys_glue.c
RFG_UA = $(dir $(OPG_SRC))pmr171_uiapps_glue.c
build/test_refuse_glue: test/test_refuse_glue.c $(OPG_SRC) $(RFG_UK) $(RFG_UA) txrefuse/txrefuse.c | build
	awk '/^    case OP_FT8_CTL:/{p=1} /^    case OP_JS8_TABLE:/{p=0} p' $(OPG_SRC) > build/rfg_link.c
	awk '/^    case ST_R_FT8: +\/\*/{p=1} /^    case ST_R_FT8_WD:/{p=0} p' $(RFG_UA) > build/rfg_523.c
	awk '/^    case ST_R_DECODER: +\/\* as ST_R_FT8/{p=1} /^    case ST_R_WEFAX_LPM:/{p=0} p' $(RFG_UA) > build/rfg_540.c
	awk '/^    case UK_A_SET_FREQ:/{p=1} /^    case UK_A_LIST_ROW:/{p=0} p' $(RFG_UK) > build/rfg_keys.c
	$(CC) $(CFLAGS) -DRFG_LINK='"$(abspath build/rfg_link.c)"' -DRFG_523='"$(abspath build/rfg_523.c)"' -DRFG_540='"$(abspath build/rfg_540.c)"' -DRFG_KEYS='"$(abspath build/rfg_keys.c)"' test/test_refuse_glue.c txrefuse/txrefuse.c -o $@
# link-chan-txoff: the link's own key-up check on a channel with its TX off, cut out of the fork's file
build/test_linktxoff_glue: test/test_linktxoff_glue.c $(OPG_SRC) $(OPC) $(OPR) txrefuse/txrefuse.c | build
	awk '/^static uint8_t tx_protect\(/{p=1} p{print} p&&/^}/{exit}' $(OPG_SRC) > build/linktxoff_fn.c
	$(CC) $(CFLAGS) -DPROTECT='"$(abspath build/linktxoff_fn.c)"' test/test_linktxoff_glue.c $(OPC) $(OPR) txrefuse/txrefuse.c -o $@
# sec-fixes-1: many frames on one byte, past a pass's cap: the head of on_msg (its switch the test's own) and pass_begin
build/test_linkburst_glue: test/test_linkburst_glue.c $(OPG_SRC) $(BTG_SRC) $(OPC) $(OPR) menuwalk/menuwalk.h $(KMS) keyslot/keymsg.h $(KSL) keyslot/keyslot.h $(CRY) crypt/crypt.h txrefuse/txrefuse.c $(MONO_OBJ) | build
	awk '/^static (void|bool) (send_error_why|vox_stop|link_stop|link_busy|pass_begin)\(/{p=1} p{print} p&&/^}/{p=0} /^static void on_msg\(/{q=1} q&&/^    switch/{print "    took(l, seq, m, now);\n}"; q=0} q{print}' $(OPG_SRC) > build/linkburst_fns.c
	awk '/^    for \(uint32_t n = 0; rx_tail/{p=1} p{print} p&&/^    }/{exit}' $(BTG_SRC) > build/linkburst_bt.c
	$(CC) $(CFLAGS) -Imenuwalk -Ikeyslot -Icrypt $(MONO_INC) -DGLUE_FNS='"$(abspath build/linkburst_fns.c)"' -DBT_LOOP='"$(abspath build/linkburst_bt.c)"' $(filter-out $(OPG_SRC) $(BTG_SRC),$(filter %.c %.o,$^)) -o $@
build/test_linkkeys_glue: test/test_linkkeys_glue.c $(OPG_SRC) $(dir $(OPG_SRC))pmr171_keys_glue.h $(OPR) keys/keys.c | build
	awk '/^static (void|bool) (keydone_flush|keydone_due_now|link_keys_off|link_keys_hello|link_keys_poll|hold_runs|key_msg|tune_owner_check|link_stop|link_key_stop)\(|^(void|int) Pmr171Oproto_(TuneRefused|KeyTunes)\(/{p=1} p{print} p&&/^}/{p=0}' $(OPG_SRC) > build/linkkeys_fns.c
	$(CC) $(CFLAGS) -I$(dir $(OPG_SRC)) -DGLUE_FNS='"$(abspath build/linkkeys_fns.c)"' test/test_linkkeys_glue.c $(OPR) keys/keys.c -o $@

build/test_streams_glue: test/test_streams_glue.c oproto/oprxaudio.c oproto/oprxaudio.h oproto/opiq.c oproto/opiq.h oproto/vectors.json $(OPG_SRC) $(USBC_SRC) $(OPR) | build
	awk '/^static (uint32_t|bool|void) (cdc_room|port_room|stream_fits|due|send_state|rxa_told|iq_middle|streams_poll)\(/{p=1} p{print} p&&/^}/{p=0}' $(OPG_SRC) > build/streams_fns.c
	awk '/^uint32_t CDC_Tx_Free\(void\)/{p=1} p{print} p&&/^}/{exit}' $(USBC_SRC) > build/cdc_free_fn.c
	awk '/^    case OP_(SUBSCRIBE|FLASH_READ): [{]/{p=1} p{print} p&&/^    }$$/{p=0}' $(OPG_SRC) > build/streams_msg.c
	$(CC) $(CFLAGS) -DVECTORS='"$(abspath oproto/vectors.json)"' -DGLUE_FNS='"$(abspath build/streams_fns.c)"' -DGLUE_MSG='"$(abspath build/streams_msg.c)"' -DCDC_FREE='"$(abspath build/cdc_free_fn.c)"' test/test_streams_glue.c $(OPR) -o $@
# fall-hd-mend: the same file in the receive-only build, and in one without the receive audio and the I/Q: how a request is answered
build/test_streams_rx build/test_streams_noaudio: build/test_streams_glue
	$(CC) $(CFLAGS) $(if $(filter %_rx,$@),-DPMR171_RX_ONLY,-DPMR171_NO_RX_AUDIO) -Wno-unused-function -Wno-unused-variable -DVECTORS='"$(abspath oproto/vectors.json)"' -DGLUE_FNS='"$(abspath build/streams_fns.c)"' -DGLUE_MSG='"$(abspath build/streams_msg.c)"' -DCDC_FREE='"$(abspath build/cdc_free_fn.c)"' test/test_streams_glue.c $(OPR) -o $@

build/test_catfreq_glue: test/test_catfreq_glue.c $(CATG_SRC) | build
	@test "$$(awk '/^void CatDriver_HandleProtocol/{p=1} p{print} p&&/^}/{exit}' $(CATG_SRC) | grep -c 'cat_kept_now();')" = 1 || { echo "catfreq glue: the main loop doesn't look at the CAT mode's dial"; exit 1; }
	awk '/^static uint32_t (b_told|cat_kept)/ || /^static (void glue_(set_(freq|mode|band)|sleep)|bool cat_kept_now)\(/{p=1} p{print} p&&(/^}/||/^static uint32_t (b_told|cat_kept)/){p=0}' $(CATG_SRC) > build/catfreq_fn.c
	grep 'case CWP_C33:' $(CATG_SRC) > build/catfreq_33.c
	$(CC) $(CFLAGS) -DCATFREQ='"$(abspath build/catfreq_fn.c)"' -DCATFREQ_33='"$(abspath build/catfreq_33.c)"' test/test_catfreq_glue.c -o $@
build/test_catptt_glue: test/test_catptt_glue.c $(CWT) $(CATG_SRC) $(FT817_SRC) $(CATDRV_SRC) $(TXPRG_SRC) | build
	awk '/^(static )?(void|int|bool|uint8_t|uint32_t) (CatDriver_CatEnableTX|CatDriver_InterfaceBufferHasData|cat_buffer_remove|CatDriver_InterfaceBufferAddData|CatDriver_CatPttActive)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(CATDRV_SRC) > build/catptt_drv.c
	awk '/^(static )?(int|void|uint8_t|uint32_t|bool) (ft817_drop|Ft817Cat_CmdPort|Ft817Cat_DropOld|Ft817Cat_AddDataOn|Ft817Cat_TxOnCat|Ft817Cat_KeyPort|Ft817Cat_DropPtt|Ft817Cat_PutCount|Ft817Cat_KeyAt|Ft817Cat_KeyRts|Ft817Cat_DropPort|Ft817Cat_NoteFall|Ft817Cat_TakeFall|Ft817Cat_KeyedNext|Ft817Cat_Room)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(FT817_SRC) > build/catptt_ft817.c
	grep -E '^(#define PMR171_CAT_IDLE_|static (bool cw_fell|uint32_t cw_fall|enum cat_iface cat_text_iface|uint32_t cat_text_at))' $(CATG_SRC) > build/catptt_fns.c
	awk '/^(static )?(void|int) (glue_set_ptt|glue_cw_text|Pmr171Cat_KeyedOn|cat_link_gone|cat_usb_service|ft817_service|Pmr171Cat_BtGone|Pmr171Cat_EeWrite|ft817_put|pmr_ring_put|Pmr171Cat_UsbLines|cat_fall_take|cat_dtr_gone|cat_tx_idle|CatDriver_DropPtt)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(CATG_SRC) >> build/catptt_fns.c
	awk '/^static void Pmr171TxProtect_Unkey\(void\)$$/{p=1} p{print} p&&/^}/{exit}' $(TXPRG_SRC) > build/catptt_unkey.c
	@test "$$(grep -c 'ts.ptt_req = false' build/catptt_unkey.c)" = 1 || { echo "catptt glue: Pmr171TxProtect_Unkey not found in $(TXPRG_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -DTXUNKEY='"$(abspath build/catptt_unkey.c)"' -DCATPTT='"$(abspath build/catptt_fns.c)"' -DFT817DRV='"$(abspath build/catptt_drv.c)"' -DFT817TAG='"$(abspath build/catptt_ft817.c)"' $(CWT) txrefuse/txrefuse.c test/test_catptt_glue.c -o $@
# cat-mode-keyed: the FT-817 mode set (07) and RadioManagement_SetDemodMode, cut out as written, refuse while keyed
build/test_ft817mode: test/test_ft817mode.c $(CATDRV_SRC) $(RM_SRC) | build
	awk '/case FT817_(SET_FREQ|MODE_SET|TOGGLE_VFO):/{p=1} /case FT817_(GET_FREQ|PTT_ON|PTT_OFF):/{p=0} p{print}' $(CATDRV_SRC) > build/ft817mode_case.c
	awk '/case FT817_SET_FREQ:/{p=1} /case FT817_GET_FREQ:/{p=0} p{print}' $(CATDRV_SRC) > build/ft817freq_case.c
	awk '/^(bool RadioManagement_ModeNeedsTranslation|void RadioManagement_SetDemodMode)\(/{p=1} p{print} p&&/^}/{p=0}' $(RM_SRC) > build/ft817mode_rm.c
	$(CC) $(CFLAGS) -DFT817MODE='"$(abspath build/ft817mode_case.c)"' -DFT817FREQ='"$(abspath build/ft817freq_case.c)"' -DRMMODE='"$(abspath build/ft817mode_rm.c)"' test/test_ft817mode.c -o $@

build/test_chanrecall_glue: test/test_chanrecall_glue.c $(CHUIG_SRC) $(RMG_SRC) chanui/chanui.h scan/scan.h | build
	awk '/^static (void (set_mode|set_mode_sides|set_mode_dig|set_cat_mode|recall_body|own_mode|scan_retune|scan_own_save))\(/{p=1} p{print} p&&/^}/{p=0}' $(CHUIG_SRC) > build/chanrecall_fns.c
	awk '/^(uint32_t RadioManagement_SSB_AutoSideBand|uint32_t RadioManagement_Dial2TuneFrequency|bool RadioManagement_(IsApplicableDemodMode|ModeNeedsTranslation))\(/{p=1} p{print} p&&/^}/{p=0}' $(RMG_SRC) > build/chanrecall_rm.c
	$(CC) $(CFLAGS) -DCHUI_FNS='"$(abspath build/chanrecall_fns.c)"' -DRM_FNS='"$(abspath build/chanrecall_rm.c)"' test/test_chanrecall_glue.c -o $@

build/test_kbdrx_glue: test/test_kbdrx_glue.c $(KBDG_SRC) $(dir $(KBDG_SRC))pmr171_kbdrx_glue.h | build
	$(CC) $(CFLAGS) -I$(dir $(KBDG_SRC)) -DKBDG_SRC='"$(abspath $(KBDG_SRC))"' test/test_kbdrx_glue.c -o $@
# JS8's screen: no word is looked up while the radio transmits (review-356)
JS8UI_SRC ?= $(dir $(FT8G_SRC))pmr171_js8_ui.c
JS8UI_LIB = arena/arena.c sbflip/sbflip.c js8/js8_modem.c js8/js8_msg.c js8/js8_station.c build/js8_tables_radio.c $(JS8C_SRC) uimodes/uimodes.c uikeys/uikeys.c mainview/mainview.c build/ftl/fft/kiss_fft.o build/ftl/fft/kiss_fftr.o
build/test_js8_ui: test/test_js8_ui.c $(wildcard test/js8ui_stub/*.h) $(JS8UI_SRC) $(JS8UI_LIB) js8/js8_compose.h | build
	cp $(JS8UI_SRC) build/js8ui_src.c
	$(CC) $(CFLAGS) -Itest/js8ui_stub -Ijs8 -Iarena -Iuimodes -Iuikeys -Imainview -I$(FTL_DIR) -I$(dir $(JS8UI_SRC)) -DUI_SRC='"$(abspath build/js8ui_src.c)"' test/test_js8_ui.c $(JS8UI_LIB) -o $@ -lm
test: build/test_js8_ui
build/test_send_glue_rx: build/audio_bits.h build/tx_source.h test/test_send_glue.c test/ft8_air.h test/midnight.h test/wsprsend.h $(wildcard test/sendglue_stub/*.h) $(FT8G_SRC) $(JS8G_SRC) $(OPG_SRC) $(SENDG_LIB) $(FX_H) js8/js8_run.h test/pttkey.h $(KEYUP) | build
	cp $(FT8G_SRC) build/ft8g_src_rx.c
	cp $(JS8G_SRC) build/js8g_src_rx.c
	awk '/case OP_JS8_SEND:/{p=1;print;next} p&&/^    case OP_/{exit} p' $(OPG_SRC) > build/sendg_case_rx.c
	sed -n '/^#ifdef PMR171_RX_ONLY/{N;/OP_CAPS/{N;N;N;p}}' $(OPG_SRC) > build/sendg_caps_rx.h
	$(CC) $(CFLAGS) -I. $(KEYUP_D) -Wno-sign-compare -DPMR171_RX_ONLY -Ijs8 -DTX_SOURCE_H='"$(abspath build/tx_source.h)"' -Itest/sendglue_stub -Itxswitch -Itxrefuse -Itxpolicy -Itxprotect -I$(dir $(FT8G_SRC)) -DGLUE_SRC='"$(abspath build/js8g_src_rx.c)"' -DJS8CASE='"$(abspath build/sendg_case_rx.c)"' -DCAPS='"$(abspath build/sendg_caps_rx.h)"' test/test_send_glue.c build/ft8g_src_rx.c $(filter %.c %.o,$(SENDG_LIB)) -o $@ -lm

# predictive text and its word list on the M7 at -Os, and one entry's state
t9-table:
	python3 -I ../tools/t9/gen_table.py t9/t9_english.c

t9-size: | build
	printf '#include "t9.h"\nt9_t t9_state;\n' > build/t9_ram.c
	for f in $(T9) build/t9_ram.c; do arm-none-eabi-gcc -std=c11 -Os -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard \
	  -ffunction-sections -fdata-sections -Wall -Wextra -Werror -It9 -Icwtext -c $$f -o build/$$(basename $$f .c).arm.o || exit 1; done
	arm-none-eabi-size -t build/t9.arm.o build/t9_words.arm.o build/t9_english.arm.o build/t9_ram.arm.o

# ours and ft8_lib's code on the M7 at -Os, apart, and the deepest stacks
M7 = arm-none-eabi-gcc -Os -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard -ffunction-sections -fdata-sections -fstack-usage
ft8-size: | build
	@mkdir -p build/m7
	for f in $(FX) $(ARN); do $(M7) -std=c11 -Wall -Wextra -Werror -Iarena -Ift8 -I$(FTL_DIR) -c $$f -o build/m7/$$(basename $$f .c).o || exit 1; done
	for f in $(FTL); do $(M7) -std=gnu11 -I$(FTL_DIR) -c $$f -o build/m7/ftl_$$(basename $$f .c).o || exit 1; done
	arm-none-eabi-size -t $(addprefix build/m7/,$(addsuffix .o,$(basename $(notdir $(FX) $(ARN))))) | tail -1
	arm-none-eabi-size -t build/m7/ftl_*.o | tail -1
	@cat build/m7/*.su | sort -k2 -n -r | head -5

# tuner: the built-in tuner's core (relay layout per model, search, TX check,
# stored matches). Its own lines, so test and check gain it without touching their lists.
test: run-tuner
check: check-tuner
.PHONY: run-tuner check-tuner
run-tuner: build/test_tuner
	./build/test_tuner
check-tuner:
	$(CC) $(CFLAGS) -Ituner -fsyntax-only $(ATU)
build/test_tuner: $(ATU) $(WTAB) tuner/tuner.h $(TXP) $(TXSW) test/test_tuner.c ../tools/watts/readings.txt test/data/meter-fit-78.txt ../docs/reports/power-steps-16dec.md eepromcal/eepromcal.h | build
	$(CC) $(CFLAGS) -Ituner -Iwattstab $(filter %.c,$^) -o $@ -lm

# tune-stages: a tune's power stage by stage, with the raw-count reading it takes
TSG      = tuner/tunestage.c
test: run-tunestage
check: check-tunestage
.PHONY: run-tunestage check-tunestage
run-tunestage: build/test_tunestage
	./build/test_tunestage
check-tunestage:
	$(CC) $(CFLAGS) -Ituner -fsyntax-only $(TSG)
# tune-wire: the tuner's search on those stages, against made-up antennas and outside tuners
test: run-tunewire
.PHONY: run-tunewire
run-tunewire: build/test_tunewire
	./build/test_tunewire
build/test_tunewire: $(TSG) tuner/tunestage.h $(ATU) tuner/tuner.h $(MTR) meters/meters.h test/test_tunewire.c | build
	$(CC) $(CFLAGS) -Ituner $(filter %.c,$^) $(TUNEWIRE_X) -o $@ -lm
build/test_tunestage: $(TSG) tuner/tunestage.h tuner/tuner.h $(MTR) meters/meters.h test/test_tunestage.c | build
	$(CC) $(CFLAGS) -Ituner $(filter %.c,$^) -o $@ -lm

build/test_tuner_glue: test/test_tuner_glue.c $(wildcard test/tunerglue_stub/*.h) $(TUNG_SRC) $(ATU) tuner/tuner.h $(TXP) $(BRD) txrefuse/txrefuse.c | build
	cp $(TUNG_SRC) build/tung_src.c
	$(CC) $(CFLAGS) -DPMR171_TUNER_RELAYS -DPMR171_CAT -Ituner -Itest/tunerglue_stub -I$(dir $(TUNG_SRC)) -DGLUE_SRC='"$(abspath build/tung_src.c)"' test/test_tuner_glue.c $(ATU) $(TSG) $(MTR) $(TXP) $(BRD) txrefuse/txrefuse.c -o $@ -lm

# tune-cat-stop: a program's PTT off over a tune, the sweep or TUNE: the three glue files whole, the program's paths cut out
SWSG_SRC ?= $(dir $(TUNG_SRC))pmr171_swrsweep_glue.c
TOFF_D = $(dir $(TUNG_SRC))
TOFF_T = $(if $(and $(wildcard $(TUNG_SRC)),$(wildcard $(SWSG_SRC)),$(wildcard $(RM_SRC))),build/test_tuneoff)
test: run-tuneoff
.PHONY: run-tuneoff
run-tuneoff: $(TOFF_T)
	$(if $(TOFF_T),timeout 300 ./build/test_tuneoff,@echo "tuneoff: skipped, no $(TUNG_SRC)")
build/test_tuneoff: test/test_tuneoff.c test/test_tuner_glue.c test/sweeplink.h $(UIK) $(wildcard test/tunerglue_stub/*.h) $(TUNG_SRC) $(SWSG_SRC) $(PTTS_SRC) $(RM_SRC) $(CATG_SRC) $(CATDRV_SRC) $(TOFF_D)pmr171_ft817.c $(TOFF_D)pmr171_oproto_glue.c $(ATU) tuner/tuner.h $(SWS) $(TXP) $(BRD) $(PTTP) $(OPR) txrefuse/txrefuse.c | build
	cp $(TUNG_SRC) build/toff_tuner.c
	cp $(SWSG_SRC) build/toff_sweep.c
	cp $(PTTS_SRC) build/toff_stop.c
	awk '/^static volatile bool kbd_tx; [/][/] below/{print} /^const int32_t ptt_debounce_time/||(!h&&/^static (bool tx_refused|volatile uint32_t tx_offs);/){print} /^(static )?(void|bool) RadioManagement_(KeyboardStop|Request_(TxOn|TxOnLine|TxOnCat|TxOnPaddle|TxOff|TxOffCmd))\([^;]*$$/{p=1} /^#define PTT_BREAK_IDLE/{h=1} /^void RadioManagement_HandlePttOnOff/{h=2} p||h{print} p&&/^}/{p=0} h==2&&/^}/{h=0}' $(RM_SRC) > build/toff_rm.c
	sed -n 's/^\(\(void\|bool\) RadioManagement_[A-Za-z_]*([^;]*)\)$$/\1;/;s/();$$/(void);/;/^[a-z]* RadioManagement_.*;$$/p' build/toff_rm.c > build/toff_rm.h
	awk '/^(static )?(void|bool) (CatDriver_CatEnableTX|CatDriver_PttOnCommand|CatDriver_CatPttActive|CatDriver_PTTKeyChangedState)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(CATDRV_SRC) > build/toff_drv.c
	{ echo "static void rts_poll(void) {"; awk '/handle emulated serial PTT Pin/{p=1} p&&/^#endif/{exit} p{print}' $(CATDRV_SRC); echo "}"; } >> build/toff_drv.c
	{ echo "static void ft817_cmd(uint8_t cmd, uint8_t *resp) { int bc = 0; switch (cmd) {"; awk '/^        case FT817_(PTT_ON|PTT_OFF|READ_TX_STATE|PTT_STATE):/{p=1} /^        case FT817_(PWR_ON|A7|READ_RX_STATE|NOOP):/{p=0} p{print}' $(CATDRV_SRC); echo "} (void)bc; }"; } >> build/toff_drv.c
	awk '/^void Ft817Cat_DropPtt\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(TOFF_D)pmr171_ft817.c > build/toff_cat.c
	awk '/^(static )?(void|uhsdr_bool) (glue_set_ptt|usb_dropped|CatDriver_CatPttActive|CatDriver_DropPtt)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(CATG_SRC) >> build/toff_cat.c
	awk '/^#endif/&&q{q=0} /^static int8_t  sweep_port/{q=1} /^#else/{q=0} q{print} /^static void tune_owner_check\(/{p=1} p{print} p&&/^}/{p=0}' $(TOFF_D)pmr171_oproto_glue.c > build/toff_link.c
	awk '/^static void (vox_stop|run)\([^;]*$$/{p=1; sub(/ run\(/, " run_app(")} p{print} p&&/^}/{p=0}' $(TOFF_D)pmr171_oproto_glue.c >> build/toff_cat.c
	@test "$$(cat build/toff_rm.c build/toff_drv.c build/toff_cat.c | grep -cE '^(static )?(void|bool|uhsdr_bool) (RadioManagement_HandlePttOnOff|RadioManagement_Request_TxOffCmd|CatDriver_CatEnableTX|glue_set_ptt|usb_dropped|vox_stop|run_app|CatDriver_DropPtt|Ft817Cat_DropPtt|CatDriver_PTTKeyChangedState)\(')" = 10 || { echo "tuneoff: a function's text not found"; exit 1; }
	$(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -DPMR171_TUNER_RELAYS -Ituner -Itest/tunerglue_stub -I$(TOFF_D) -idirafter test/pttstop_stub -DGLUE_SRC='"$(abspath build/toff_tuner.c)"' -DTO_RM='"$(abspath build/toff_rm.c)"' -DTO_RMH='"$(abspath build/toff_rm.h)"' -DTO_DRV='"$(abspath build/toff_drv.c)"' -DTO_CAT='"$(abspath build/toff_cat.c)"' -DTO_LINK='"$(abspath build/toff_link.c)"' -c test/test_tuneoff.c -o build/toff_test.o
	$(CC) $(CFLAGS) -DPMR171_CAT -Ituner -Itest/tunerglue_stub -I$(TOFF_D) -idirafter test/pttstop_stub build/toff_test.o build/toff_sweep.c build/toff_stop.c $(UIK) $(ATU) $(TSG) $(MTR) $(SWS) $(TXP) $(BRD) $(PTTP) $(OPR) txrefuse/txrefuse.c -o $@ -lm

# fix-133-3: the tuner glue's start_tune and the txprotect glue's inputs, cut from the fork's text: skipped when it isn't there
TUNG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.c
TXPRG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txprotect_glue.c
MTRG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_meters_glue.c
# fix-364c: the key line with a panel's note on it, keybar_draw cut from the main view's glue
KBG_SRC = $(dir $(TUNG_SRC))pmr171_mainview_glue.c
# fix-364d: and the key glue's notes, tx_watch and the end of its Poll, which time the note and take it off
UKG_SRC = $(dir $(TUNG_SRC))pmr171_uikeys_glue.c
KBG_T = $(if $(wildcard $(KBG_SRC)),build/test_keybar_glue)
test: run-keybar-glue
run-keybar-glue: $(KBG_T)
	$(if $(KBG_T),timeout 300 ./build/test_keybar_glue,@echo "keybar glue: skipped, no $(KBG_SRC)")
KBG_C = test/test_keybar_glue.c $(MV) $(UIK) $(KEY) $(TXP) $(BRD) rxpanel/rxpanel.c rxpanel/cwpanel.c
build/test_keybar_glue: $(KBG_C) $(KBG_SRC) $(UKG_SRC) $(UIDRV_SRC) uikeys/alertline.h | build
	awk '/^(void Pmr171UiKeys_Note|bool Pmr171UiKeys_Panel(Note|Hold)|static bool tx_watch)\(/{p=1} p{print} /^}/{p=0}' $(UKG_SRC) > build/ukg_fn.c
	awk '/^static void UiDriver_(ShowNote|ShowTrip|HoldNote)\(const char \*txt\)$$/{p=1} p{print} /^}/{p=0}' $(UIDRV_SRC) > build/ukg_drv.c
	@test "$$(grep -c '^}' build/ukg_drv.c)" = 3 || { echo "keybar glue: the notes' three functions not found in $(UIDRV_SRC)"; exit 1; }
	awk '/^    const bool on = uk_bar_on\(&st\)/{p=1} p{print} p&&/^    }$$/{exit}' $(UKG_SRC) > build/ukg_poll.c
	@test "$$(grep -c '^}' build/ukg_fn.c) $$(grep -c SetKeyBar build/ukg_poll.c)" = "4 1" || { echo "keybar glue: the key glue's parts not found in $(UKG_SRC)"; exit 1; }
	awk '/^static void keybar_draw\(void\)$$/{p=1} p{print} p&&/^}/{exit}' $(KBG_SRC) > build/keybar_fn.c
	@test "$$(grep -c 'keybar_draw(void)' build/keybar_fn.c)" = 1 || { echo "keybar glue: keybar_draw not found in $(KBG_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -DKEYBAR_FN='"$(abspath build/keybar_fn.c)"' -DUKG_FN='"$(abspath build/ukg_fn.c)"' -DPOLL_FN='"$(abspath build/ukg_poll.c)"' -DDRV_FN='"$(abspath build/ukg_drv.c)"' $(KBG_C) -o $@ -lm

# watts-screen: the power's words on every screen, the functions cut from the glues' text
PWORDS_T = $(if $(wildcard $(UKG_SRC)),build/test_pwrwords)
PWORDS_D = $(dir $(UKG_SRC))
test: run-pwrwords
.PHONY: run-pwrwords
run-pwrwords: $(PWORDS_T)
	$(if $(PWORDS_T),timeout 300 ./build/test_pwrwords,@echo "pwrwords: skipped, no $(UKG_SRC)")
build/test_pwrwords: test/test_pwrwords.c $(UKG_SRC) $(PWORDS_D)pmr171_chanui_glue.c $(PWORDS_D)pmr171_uiapps_glue.c $(PWORDS_D)pmr171_mainview_glue.c $(MV) $(UIK) $(WSET) $(RXV) $(WTAB) $(PWRT) $(EXP) $(EEC) | build
	awk '/^(const char\* Pmr171UiKeys_PwrText|static uint16_t vu_dw|static const char\* pwr_text|void Pmr171UiKeys_PowerNote|int Pmr171UiKeys_PowerKey|static pwrtab_kind_t chan_kind|static int chan_chip|const char \*chanui_watts_(text|why)|void st_row_text)\(/{p=1} p{print} p&&(/^}/||/^const.*}$$/){p=0}' $(UKG_SRC) $(PWORDS_D)pmr171_chanui_glue.c $(PWORDS_D)pmr171_uiapps_glue.c > build/pwrwords_fn.c
	awk '/^    char pw\[[0-9]+\];/{p=1} p{print} /^    strip_add\(&it, pwt, pwc\);/{exit}' $(PWORDS_D)pmr171_mainview_glue.c > build/pwrwords_strip.c
	awk '/^void Pmr171MainView_TunerIcon\(/{p=1} p{print} p&&/^}/{exit}' $(PWORDS_D)pmr171_mainview_glue.c > build/pwrwords_icon.c
	@test "$$(grep -c '^    pwr_win = Pmr171EepromCal_WindowOn() != 0;' $(PWORDS_D)pmr171_mainview_glue.c)" = 1 || { echo "pwrwords: error: the strip doesn't keep the guard's row it was drawn on"; exit 1; }
	@test "$$(grep -c '^    pwr_step = RadioManagement_PowerStep();' $(PWORDS_D)pmr171_mainview_glue.c)" = 1 || { echo "pwrwords: error: the strip doesn't keep the step it was drawn at"; exit 1; }
	@test "$$(grep -c '}$$' build/pwrwords_fn.c | awk '{print ($$1>=8)}') $$(grep -c "^    strip_add" build/pwrwords_strip.c)" = "1 3" || { echo "pwrwords: the glues' parts not found"; exit 1; }
	@test "$$(grep -c "^ *strip_add(&it," $(PWORDS_D)pmr171_mainview_glue.c)" = "$$(sed -n "s/^#define STRIP_MAX  *\([0-9]*\)u.*/\1/p" $(PWORDS_D)pmr171_mainview_glue.c)" || { echo "pwrwords: the top line's items and STRIP_MAX differ"; exit 1; }
	$(CC) $(CFLAGS) -Iwattset -Iwattstab -DWORDS_FN='"$(abspath build/pwrwords_fn.c)"' -DSTRIP_FN='"$(abspath build/pwrwords_strip.c)"' -DICON_FN='"$(abspath build/pwrwords_icon.c)"' test/test_pwrwords.c $(MV) $(UIK) $(WSET) $(RXV) $(WTAB) $(PWRT) $(EXP) $(EEC) -o $@ -lm

# a note held under a panel or a trip has an age limit: the two functions cut from the key glue's text
HELDN_T = $(if $(wildcard $(UKG_SRC)),build/test_heldnote)
test: run-heldnote
.PHONY: run-heldnote
run-heldnote: $(HELDN_T)
	$(if $(HELDN_T),timeout 300 ./build/test_heldnote,@echo "heldnote: skipped, no $(UKG_SRC)")
build/test_heldnote: test/test_heldnote.c $(UKG_SRC) uikeys/uikeys.h | build
	awk '/^static char note_raw/{p=1} p{print} /^const char \*Pmr171UiKeys_HeldNote/{h=1} h&&/^}/{exit}' $(UKG_SRC) > build/heldnote_fn.c
	@test "$$(grep -c '^}' build/heldnote_fn.c)" = 2 || { echo "heldnote: the two functions not found in $(UKG_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -DHELD_FN='"$(abspath build/heldnote_fn.c)"' test/test_heldnote.c -o $@

# preamp-row: the Preamp row, the RF and IF panel and CAT 0x17 are one value: the glues' own text, cut out
PREG_CAT ?= $(CATG_SRC)
PREG_UA  ?= $(dir $(CATG_SRC))pmr171_uiapps_glue.c
PREG_UK  ?= $(dir $(CATG_SRC))pmr171_uikeys_glue.c
PREG_T = $(if $(wildcard $(CATG_SRC)),build/test_preamp_glue)
test: run-preamp-glue
.PHONY: run-preamp-glue
run-preamp-glue: $(PREG_T)
	$(if $(PREG_T),timeout 300 ./build/test_preamp_glue,@echo "preamp glue: skipped, no $(CATG_SRC)")
PREG_C = test/test_preamp_glue.c settings/settings.c $(UIM) uikeys/uikeys.c $(RXP)
build/test_preamp_glue: $(PREG_C) $(PREG_CAT) $(PREG_UA) $(PREG_UK) settings/settings.h rxpanel/rxpanel.h uikeys/uikeys.h | build
	awk '/^static void glue_rx_ctl\(/{f=1} f&&/^    case RXP_RFG:/{p=1} f&&/^    case RXP_IFG:/{exit} p' $(PREG_CAT) > build/preg_ctl.c
	awk '/^int32_t Pmr171Cat_RxGet\(/{f=1} f&&/^    case RXP_(RFG|AMP):/{print} f&&/^}/{exit}' $(PREG_CAT) > build/preg_get.c
	awk '/^static void glue_set_level\(/{p=1} p&&/^    cwp_ctl_t w;/{print "}"; exit} p' $(PREG_CAT) > build/preg_cat.c
	awk '/^void Pmr171Cat_RxSet\(/{p=1} p{print} p&&/^}/{exit}' $(PREG_CAT) | sed 's/^void Pmr171Cat_RxSet/static &/' >> build/preg_cat.c
	grep -E '^    case ST_R_(RF_GAIN|PREAMP): +return ' $(PREG_UA) > build/preg_rowget.c
	grep -E '^    case ST_R_(RF_GAIN|PREAMP): +Pmr171Cat_RxSet' $(PREG_UA) > build/preg_rowset.c
	awk '/^static void rx_rows_poll\(/{p=1} p{print} p&&/^}/{exit}' $(PREG_UA) > build/preg_page.c
	awk '/^static void rx_follow_poll\(/{p=1} p{print} p&&/^}/{exit}' $(PREG_UK) > build/preg_follow.c
	$(CC) $(CFLAGS) $(foreach d,CTL_CASES:ctl GET_CASES:get CAT_FNS:cat ROW_GET:rowget ROW_SET:rowset PAGE_FN:page FOLLOW_FN:follow,-D$(word 1,$(subst :, ,$(d)))='"$(abspath build/preg_$(word 2,$(subst :, ,$(d))).c)"') $(PREG_C) -o $@

# app-noise: the rows NB, DSP mode and Notch frequency are the DSP panel's own values: the glues' own text, cut out
DSPR_UA ?= $(dir $(CATG_SRC))pmr171_uiapps_glue.c
DSPR_MG ?= $(dir $(CATG_SRC))pmr171_menu_glue.c
DSPR_T = $(if $(wildcard $(CATG_SRC)),build/test_dsprows_glue)
test: run-dsprows-glue
.PHONY: run-dsprows-glue
run-dsprows-glue: $(DSPR_T)
	$(if $(DSPR_T),timeout 300 ./build/test_dsprows_glue,@echo "dsp rows glue: skipped, no $(CATG_SRC)")
DSPR_C = test/test_dsprows_glue.c settings/settings.c $(UIM) uikeys/uikeys.c dspctl/dspctl.c
build/test_dsprows_glue: $(DSPR_C) $(DSPR_UA) $(DSPR_MG) settings/settings.h uikeys/uikeys.h dspctl/dspctl.h | build
	awk '/^int32_t Pmr171Menu_ModeGet\(/{p=1} /^_Static_assert/{q=1} p&&!q{print} q&&/;$$/{q=0} /^void Pmr171Menu_ModeSet\(/{e=1} e&&/^}/{exit}' $(DSPR_MG) > build/dspr_menu.c
	grep -E '^    case ST_R_(NB_ON|DSP_MODE|NOTCH_F): +return ' $(DSPR_UA) > build/dspr_get.c
	awk '/^static int row_set\(/{f=1} f&&/^    if \(ts.txrx_mode == TRX_MODE_TX \|\| ts.ptt_req\)/{p=1} p{print} p&&/^    }/{exit}' $(DSPR_UA) > build/dspr_tx.c
	awk '/^static int row_set\(/{f=1} f&&/^    case ST_R_NB_ON:/{p=1} f&&/^    case ST_R_NB:/{exit} p' $(DSPR_UA) > build/dspr_set.c
	$(CC) $(CFLAGS) -Idspctl $(foreach d,MENU_FNS:menu ROW_GET:get ROW_TX:tx ROW_SET:set,-D$(word 1,$(subst :, ,$(d)))='"$(abspath build/dspr_$(word 2,$(subst :, ,$(d))).c)"') $(DSPR_C) -o $@

# rit-heard: RIT moves the receiver with the dial still (rx_apply, SetRit and the main loop's own question)
RITG_UI ?= $(dir $(CATG_SRC))../ui/ui_driver.c
RITG_T = $(if $(wildcard $(PREG_UK)),build/test_rit_glue)
test: run-rit-glue
.PHONY: run-rit-glue
run-rit-glue: $(RITG_T)
	$(if $(RITG_T),timeout 300 ./build/test_rit_glue,@echo "rit glue: skipped, no $(PREG_UK)")
build/test_rit_glue: test/test_rit_glue.c $(UIM) uikeys/uikeys.c uikeys/uikeys.h $(PREG_UK) $(RITG_UI) | build
	awk '/^static void rx_apply\(void\)/{p=1} p{print} p&&/^}/{exit}' $(PREG_UK) > build/ritg_apply.c
	awk '/^void Pmr171UiKeys_SetRit\(/{p=1} p{print} p&&/^}/{exit}' $(PREG_UK) > build/ritg_set.c
	awk '/^[ \t]*else if \(df\.temp_factor_changed /{sub(/^[ \t]*else if/, "||"); print}' $(RITG_UI) > build/ritg_loop.c
	@test "$$(grep -c 'ts.tune_freq != ts.tune_freq_req' build/ritg_loop.c)" = 1 || { echo "rit glue: the main loop's question not found in $(RITG_UI)"; exit 1; }
	$(CC) $(CFLAGS) $(foreach d,APPLY_FN:apply SET_FN:set LOOP_ASKS:loop,-D$(word 1,$(subst :, ,$(d)))='"$(abspath build/ritg_$(word 2,$(subst :, ,$(d))).c)"') test/test_rit_glue.c $(UIM) uikeys/uikeys.c -o $@

TUNG_T = $(if $(and $(wildcard $(TUNG_SRC)),$(wildcard $(TXPRG_SRC)),$(wildcard $(MTRG_SRC))),build/test_tune_glue)
test: run-tune-glue
run-tune-glue: $(TUNG_T)
	$(if $(TUNG_T),timeout 300 ./build/test_tune_glue,@echo "tune glue: skipped, no $(TUNG_SRC)")
build/test_tune_glue: test/test_tune_glue.c $(TUNG_SRC) $(TXPRG_SRC) $(MTRG_SRC) $(ATU) $(TXP) $(TXPR) txrefuse/txrefuse.c | build
	awk '/^static const char \*start_tune\(/{p=1} p{print} p&&/^}/{exit}' $(TUNG_SRC) > build/tuneglue_start.c
	awk '/^    txpr_in_t in = \{/{p=1} p{print} p&&/^    \};/{exit}' $(TXPRG_SRC) > build/tuneglue_in.c
	awk '/^static _Bool auto_source_held\(void\)/{p=1} p{print} p&&/^}/{exit}' $(TUNG_SRC) > build/tuneglue_held.c
	@test "$$(grep -c 'auto_source_held(void)' build/tuneglue_held.c)" = 1 || { echo "tune glue: auto_source_held not found in $(TUNG_SRC)"; exit 1; }
	awk '/^const char \*Pmr171TxProtect_Tick\(/{p=1; next} p&&/^\{/{next} p{print} p&&/^    last_ms = ms;/{exit}' $(TXPRG_SRC) > build/tuneglue_head.c
	@test "$$(grep -c '^    last_ms = ms;' build/tuneglue_head.c)" = 1 || { echo "tune glue: Pmr171TxProtect_Tick's opening not found in $(TXPRG_SRC)"; exit 1; }
	awk '/^static uint8_t auto_no_band/{p=1} p{print} p&&/^}/{exit}' $(TUNG_SRC) >> build/tuneglue_start.c
	awk '/^static void rly_begin\(/{p=1} p{print} p&&/^}/{exit}' $(TUNG_SRC) >> build/tuneglue_start.c
	awk '/^static uint8_t (range_now|tune_step_at|level_for)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(TUNG_SRC) >> build/tuneglue_start.c
	@test "$$(grep -cE '^static uint8_t (range_now|tune_step_at)\(' build/tuneglue_start.c)" = 2 || { echo "tune glue: range_now or tune_step_at not found in $(TUNG_SRC)"; exit 1; }
	@test "$$(grep -c '^static uint8_t level_for(uint32_t hz)$$' build/tuneglue_start.c)" = 1 || { echo "tune glue: level_for's body not found in $(TUNG_SRC)"; exit 1; }
	@test "$$(grep -c 'auto_start(uint32_t' build/tuneglue_start.c)" = 1 || { echo "tune glue: auto_start not found in $(TUNG_SRC)"; exit 1; }
	@test "$$(grep -c '^static void rly_begin(' build/tuneglue_start.c)" = 1 || { echo "tune glue: rly_begin not found in $(TUNG_SRC)"; exit 1; }
	@test "$$(grep -c rly_forget build/tuneglue_start.c)" = 1 || { echo "tune glue: start_tune not found in $(TUNG_SRC)"; exit 1; }
	@test "$$(grep -c Pmr171Tuner_SwrHeld build/tuneglue_in.c)" = 1 || { echo "tune glue: swr_tune's line not found in $(TXPRG_SRC)"; exit 1; }
	awk '/^#define TUN_SAVE_TRIES/{p=1} p{print} p&&/^static const char \*save_after\(/{q=1} q&&/^}/{exit}' $(TUNG_SRC) > build/tuneglue_save.c
	@test "$$(grep -c 'return "Tune: match not saved' build/tuneglue_save.c)" = 1 || { echo "tune glue: the record's retry (save_after) not found in $(TUNG_SRC)"; exit 1; }
	@test "$$(grep -c 'if (!say && save_due(ms))' $(TUNG_SRC))" = 1 || { echo "tune glue: the tick's save_due not found in $(TUNG_SRC)"; exit 1; }
	grep '^ *Pmr171TxProtect_SwrResult(m->' $(MTRG_SRC) > build/tuneglue_meters.c || true
	@test "$$(grep -c 'Pmr171TxProtect_SwrResult(.*);$$' build/tuneglue_meters.c)" = 1 || { echo "tune glue: the tune floor's line not found in $(MTRG_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -Ituner -DSTART='"$(abspath build/tuneglue_start.c)"' -DIN='"$(abspath build/tuneglue_in.c)"' -DHELD='"$(abspath build/tuneglue_held.c)"' -DHEAD='"$(abspath build/tuneglue_head.c)"' -DMETERS='"$(abspath build/tuneglue_meters.c)"' -DSAVE='"$(abspath build/tuneglue_save.c)"' test/test_tune_glue.c $(ATU) $(TXP) $(TXPR) txrefuse/txrefuse.c -o $@ -lm

# relay-rest-hf-2 (review-255b): the real key-up gate (tx_hz, rly_quiet, Pmr171Tuner_KeyGate) and the TX switch's
# Pmr171TxSwitch_VuPath, cut from the fork's text: skipped when it isn't there
TXSG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txswitch_glue.c
KGG_T = $(if $(and $(wildcard $(TUNG_SRC)),$(wildcard $(TXSG_SRC))),build/test_keygate_glue)
test: run-keygate-glue
run-keygate-glue: $(KGG_T)
	$(if $(KGG_T),timeout 300 ./build/test_keygate_glue,@echo "keygate glue: skipped, no $(TUNG_SRC)")
build/test_keygate_glue: test/test_keygate_glue.c $(TUNG_SRC) $(TXSG_SRC) $(ATU) $(TXSW) | build
	awk '/^static uint32_t tx_hz\(void\)/{p=1} p{print} p&&/^}/{exit}' $(TUNG_SRC) > build/keygate_fn.c
	grep '^static int rly_quiet(void)' $(TUNG_SRC) >> build/keygate_fn.c || true
	awk '/^int Pmr171Tuner_KeyGate\(void\)/{p=1} p{print} p&&/^}/{exit}' $(TUNG_SRC) >> build/keygate_fn.c
	@test "$$(grep -c -e '^static uint32_t tx_hz(void)$$' -e '^static int rly_quiet(void)' -e '^int Pmr171Tuner_KeyGate(void)$$' build/keygate_fn.c)" = 3 || { echo "keygate glue: tx_hz, rly_quiet or Pmr171Tuner_KeyGate not found in $(TUNG_SRC)"; exit 1; }
	awk '/^static const txsw_row_t \*row\(void\)/{p=1} p{print} p&&/^}/{exit}' $(TXSG_SRC) > build/keygate_vu.c
	awk '/^int Pmr171TxSwitch_VuPath\(uint32_t hz\)/{p=1} p{print} p&&/^}/{exit}' $(TXSG_SRC) >> build/keygate_vu.c
	@test "$$(grep -c -e '^static const txsw_row_t \*row(void)$$' -e '^int Pmr171TxSwitch_VuPath(uint32_t hz)$$' build/keygate_vu.c)" = 2 || { echo "keygate glue: row or Pmr171TxSwitch_VuPath not found in $(TXSG_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -Ituner -I$(dir $(TUNG_SRC)) -DPMR171_TUNER_RELAYS -DKEYGATE='"$(abspath build/keygate_fn.c)"' -DVUPATH='"$(abspath build/keygate_vu.c)"' test/test_keygate_glue.c $(ATU) $(TXSW) -o $@ -lm

# ldpc16 (datac-ldpc): our int16 layered min-sum LDPC decoder for the DATAC
# modes, checked against codec2's; a block of its own like crypt's
LDP      = datac/ldpc16.c
# every code within 0.3 dB since self-corrected min-sum; the quick run takes about
# 8 s, codec2's own decoder most of it (docs/reports/datac-ldpc.md), kept in test
# because the radio's data receive runs this decoder
test: run-ldpc16
check: check-ldpc16
.PHONY: run-ldpc16 check-ldpc16 ldpc16-table
run-ldpc16: build/test_ldpc16
	timeout 300 ./build/test_ldpc16
check-ldpc16:
	$(CC) $(CFLAGS) -Idatac -fsyntax-only $(LDP)
# the 0.2 dB sweep and the loss at 10 % frame error (a few minutes)
ldpc16-table: build/test_ldpc16
	timeout 1800 ./build/test_ldpc16 --table
build/test_ldpc16: $(LDP) datac/ldpc16.h datac/datac.h test/test_ldpc16.c $(C2_LIB) | build
	$(CC) $(CFLAGS) -Idatac -isystem $(C2_DIR)/src $(LDP) test/test_ldpc16.c $(C2_LIB) -o $@ -lm

# SSTV send and receive (firmware/sstv), a block of its own like crypt's
SSTV     = sstv/sstv.c sstv/sstv_rx.c
test: run-sstv
check: check-sstv
.PHONY: run-sstv check-sstv
run-sstv: build/test_sstv
	timeout 900 ./build/test_sstv
check-sstv:
	$(CC) $(CFLAGS) -Isstv -fsyntax-only $(SSTV)
build/test_sstv: $(SSTV) sstv/sstv.h sstv/sstv_ring.h sstv/sstv_send.h test/test_sstv.c | build
	$(CC) $(CFLAGS) -Isstv $(filter %.c,$^) -o $@ -lm

# digstep: the digital mode's two steps past the number FreeDV had (ui_menu.c, ui_driver.c), cut out of the fork
DSTEP_UI  = $(dir $(OPG_SRC))../ui
DSTEP_SRC = $(UIDRV_SRC) $(DSTEP_UI)/menu/ui_menu.c $(DSTEP_UI)/radio_management.h
DSTEP_T   = $(if $(wildcard $(UIDRV_SRC)),build/test_digstep)
test: run-digstep
.PHONY: run-digstep
run-digstep: $(DSTEP_T)
	$(if $(DSTEP_T),timeout 300 ./build/test_digstep,@echo "digital mode steps: skipped, no $(UIDRV_SRC)")
build/test_digstep: test/test_digstep.c test/glue_cut.awk $(DSTEP_SRC) | build
	awk '/^ *DigitalMode_None = 0,/{p=1} /^}/{if(p)exit} p{print}' $(DSTEP_UI)/radio_management.h > build/digstep_enum.inc
	awk -f test/glue_cut.awk -v re='^(static |inline )*(uint32_t change_and_wrap_uint|void incr_wrap_uint8|void UiAction_ChangeDigitalMode)[(]' $(UIDRV_SRC) > build/digstep_fn.c
	awk -f test/glue_cut.awk -v re='^bool .* UiDriverMenuItemChangeUInt8[(]' $(DSTEP_UI)/menu/ui_menu.c >> build/digstep_fn.c
	awk '/^    case MENU_DIGITAL_MODE_SELECT:/{p=1} p{print} p&&/^        break;/{exit}' $(DSTEP_UI)/menu/ui_menu.c > build/digstep_case.c
	$(CC) $(CFLAGS) -DDIGSTEP_ENUM='"$(abspath build/digstep_enum.inc)"' -DDIGSTEP_FN='"$(abspath build/digstep_fn.c)"' -DDIGSTEP_CASE='"$(abspath build/digstep_case.c)"' test/test_digstep.c -o $@

# Weather fax receive (firmware/wefax), a block of its own like sstv's
WEFAX    = wefax/wefax_rx.c
test: run-wefax
check: check-wefax
.PHONY: run-wefax check-wefax
run-wefax: build/test_wefax
	timeout 900 ./build/test_wefax
check-wefax:
	$(CC) $(CFLAGS) -Iwefax -fsyntax-only $(WEFAX)
build/test_wefax: $(WEFAX) wefax/wefax.h test/test_wefax.c | build
	$(CC) $(CFLAGS) -Iwefax $(filter %.c,$^) -o $@ -lm

# arq (arq-host): our ARQ's frames and session engine, docs/arq-design.md §2
ARQ      = arq/arq.c
test: run-arq
check: check-arq
.PHONY: run-arq check-arq
run-arq: build/test_arq
	timeout 300 ./build/test_arq
check-arq:
	$(CC) $(CFLAGS) -Iarq -fsyntax-only $(ARQ)
	$(CC) $(CFLAGS) -Iarq -Icryptdata -Icrypt -Ikeyslot -Irng -fsyntax-only arq/arq_crypt.c
build/test_arq: $(ARQ) arq/arq.h test/test_arq.c | build
	$(CC) $(CFLAGS) -Iarq $(filter %.c,$^) -o $@
test: run-arqsim
.PHONY: run-arqsim
run-arqsim: build/test_arqsim
	timeout 300 ./build/test_arqsim
build/test_arqsim: $(ARQ) arq/arq.h test/test_arqsim.c | build
	$(CC) $(CFLAGS) -Iarq $(filter %.c,$^) -o $@
# arq-lean: two stations through datac's audio; slow, so by name only (not in test)
.PHONY: arqmodem
arqmodem: build/test_arqmodem
	timeout 900 ./build/test_arqmodem
.PHONY: arqmodem-mpp
arqmodem-mpp: build/test_arqmodem
	ARQMODEM_MPP=1 timeout 900 ./build/test_arqmodem
build/test_arqmodem: $(ARQ) arq/arq.h $(DTC) datac/ldpc16.c datac/ldpc16.h datac/busy.c datac/busy.h datac/datac.h datac/datac_heap.h test/test_arqmodem.c $(C2_LIB) | build
	$(CC) $(CFLAGS) -Iarq -Idatac -isystem $(C2_DIR)/src $(ARQ) $(DTC) datac/ldpc16.c datac/busy.c test/test_arqmodem.c $(C2_LIB) $(DTC_LD) -o $@ -lm
test: run-arqx
.PHONY: run-arqx
run-arqx: build/test_arqx
	timeout 300 ./build/test_arqx
build/test_arqx: $(ARQ) arq/arq.h arq/arq_crypt.c arq/arq_crypt.h $(CDT) cryptdata/cryptdata.h keyslot/keyslot.c keyslot/keyslot.h rng/rng.c rng/rng.h packet/ax25.c packet/ax25.h $(CRY) crypt/crypt.h test/test_arqx.c $(MONO_OBJ) | build
	$(CC) $(CFLAGS) -Iarq -Icryptdata -Icrypt -Ikeyslot -Irng $(MONO_INC) $(filter %.c %.o,$^) -o $@

# olivia: Olivia and Contestia (coverage row 34), host-tested; its own lines
OLV      = olivia/ol_core.c olivia/ol_tx.c olivia/ol_rx.c
test: run-olivia
check: check-olivia
.PHONY: run-olivia check-olivia
run-olivia: build/test_olivia
	timeout 900 ./build/test_olivia
check-olivia:
	$(CC) $(CFLAGS) -Iolivia -fsyntax-only $(OLV)
build/test_olivia: $(ARN) $(OLV) olivia/olivia.h test/test_olivia.c | build
	$(CC) $(CFLAGS) -Iolivia $(filter %.c,$^) -lm -o $@

# olivia glue: the Olivia send, TEXT_SEND target 4 (olivia-tx); its own lines
OLG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_olivia_glue.c
OLG_T = $(if $(wildcard $(OLG_SRC)),build/test_olivia_glue)
test: run-olivia-glue
.PHONY: run-olivia-glue
run-olivia-glue: $(OLG_T)
	$(if $(OLG_T),timeout 600 ./build/test_olivia_glue,@echo "olivia glue: skipped, no $(OLG_SRC)")
build/test_olivia_glue: test/test_olivia_glue.c $(wildcard test/olvglue_stub/*.h) $(OLG_SRC) $(ARN) $(OLV) $(RSM) test/pttkey.h $(KEYUP) | build
	cp $(OLG_SRC) build/olg_src.c
	$(CC) $(CFLAGS) $(KEYUP_D) -Itest/olvglue_stub -I$(dir $(OLG_SRC)) -Iarena -Iolivia -Irsmp -Ioproto -DOLG_SRC='"$(abspath build/olg_src.c)"' test/test_olivia_glue.c $(ARN) $(OLV) $(RSM) -lm -o $@

# hell glue: Feld Hell's send, TEXT_SEND target 5 (hell-send); its own lines
HLG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_hell_glue.c
HLG_T = $(if $(wildcard $(HLG_SRC)),build/test_hell_glue)
test: run-hell-glue
.PHONY: run-hell-glue
run-hell-glue: $(HLG_T)
	$(if $(HLG_T),timeout 600 ./build/test_hell_glue,@echo "hell glue: skipped, no $(HLG_SRC)")
build/test_hell_glue: test/test_hell_glue.c $(wildcard test/olvglue_stub/*.h) $(HLG_SRC) $(HELL) hell/hell.h hell/font.inc sbflip/sbflip.c | build
	cp $(HLG_SRC) build/hlg_src.c
	$(CC) $(CFLAGS) -Itest/olvglue_stub -I$(dir $(HLG_SRC)) -Ioproto -DHLG_SRC='"$(abspath build/hlg_src.c)"' test/test_hell_glue.c $(HELL) sbflip/sbflip.c -lm -o $@

# the WSPR glue, copied so the send test's stub headers come before the fork's
build/wspr_src.c: $(dir $(FT8G_SRC))pmr171_wspr_glue.c | build
	cp $< $@
# wspr-send: a beacon's samples through our receiver, its slots and every stop
WSPRT    = wspr/wspr_tx.c sbflip/sbflip.c
test: run-wspr-tx
.PHONY: run-wspr-tx
run-wspr-tx: build/test_wspr_tx
	timeout 900 ./build/test_wspr_tx
build/test_wspr_tx: test/test_wspr_tx.c wspr/wspr_tx.h wspr/wspr.h sbflip/sbflip.h $(ARN) $(WSPR) $(WSPRT) | build
	$(CC) $(CFLAGS) -Iwspr -Isbflip test/test_wspr_tx.c $(ARN) $(WSPR) $(WSPRT) -lm -o $@
# wspr glue: the decode's time limit, so the next slot is never lost (wspr-better-2); its own lines
WSG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_wspr_glue.c
WSG_T = $(if $(wildcard $(WSG_SRC)),build/test_wspr_glue)
test: run-wspr-glue
.PHONY: run-wspr-glue
run-wspr-glue: $(WSG_T)
	$(if $(WSG_T),timeout 600 ./build/test_wspr_glue,@echo "wspr glue: skipped, no $(WSG_SRC)")
# review-wspr-send-2: what a session's end or control given back does (L3), and the panel's Send row (L6)
WSU_SRC = $(dir $(WSG_SRC))pmr171_wspr_ui.c
test: run-wspr-page
.PHONY: run-wspr-page
run-wspr-page: $(if $(WSG_T),build/test_wspr_page)
	$(if $(WSG_T),./build/test_wspr_page,@echo "wspr page: skipped, no $(WSU_SRC)")
build/test_wspr_page: test/test_wspr_page.c test/glue_cut.awk $(WSU_SRC) $(OPG_SRC) $(dir $(WSG_SRC))pmr171_wsprtx_glue.h uikeys/uikeys.h | build
	awk -f test/glue_cut.awk -v re='^(static const char [*]take_pick[(]|bool Pmr171WsprUi_Key[(].*msg[)]$$|enum [{] P_SEND|static uint8_t (pick|pan,)|static const uint8_t ev|static const char [*]note;)' $(WSU_SRC) > build/wspr_page.c
	$(CC) $(CFLAGS) -I$(dir $(WSG_SRC)) -DCUT='"$(abspath build/wspr_page.c)"' -DOPG='"$(abspath $(OPG_SRC))"' test/test_wspr_page.c -o $@
build/test_wspr_glue: test/test_wspr_glue.c $(wildcard test/wsprglue_stub/*.h) $(WSG_SRC) $(dir $(WSG_SRC))pmr171_wspr_glue.h $(ARN) $(WSPR) wspr/wspr.h | build
	$(CC) $(CFLAGS) -DPMR171_RX_ONLY -Itest/wsprglue_stub -I$(dir $(WSG_SRC)) test/test_wspr_glue.c $(WSG_SRC) $(ARN) $(WSPR) -lm -o $@

# A-CALL's own glue on the real text sender: three calls in CW, RTTY and PSK31, the starts and the stops (acall-digi); its own lines
AGX_T = $(if $(and $(wildcard $(AGL_SRC)),$(wildcard $(CWG_SRC))),build/test_acall_text)
test: run-acall-text
.PHONY: run-acall-text
run-acall-text: $(AGX_T)
	$(if $(AGX_T),timeout 300 ./build/test_acall_text,@echo "acall text: skipped, no $(AGL_SRC)")
build/test_acall_text: test/test_acall_text.c $(wildcard test/acallglue_stub/*.h test/cwglue_stub/*.h) $(AGL_SRC) $(CWG_SRC) $(HLG_SRC) $(HELL) hell/hell.h hell/font.inc sbflip/sbflip.h acall/acall.c keys/keys.c keys/keys.h t9/t9.c t9/t9_words.c t9/t9_noen.c $(CWT) menuwalk/menuwalk.c settings/settings.c $(UIM) uikeys/uikeys.c txrefuse/txrefuse.c $(TXP) | build
	cp $(AGL_SRC) build/agx_acall.c
	cp $(CWG_SRC) build/agx_cwtext.c
	cp $(HLG_SRC) build/agx_hell.c
	$(CC) $(CFLAGS) -Wno-sign-compare -Wno-format-truncation -Itest/acallglue_stub -Itest/cwglue_stub -Imenuwalk -I$(dir $(AGL_SRC)) -DAGL_SRC='"$(abspath build/agx_acall.c)"' -DCWG_SRC='"$(abspath build/agx_cwtext.c)"' -DHLG_SRC='"$(abspath build/agx_hell.c)"' test/test_acall_text.c $(HELL) acall/acall.c keys/keys.c t9/t9.c t9/t9_words.c t9/t9_noen.c $(CWT) menuwalk/menuwalk.c settings/settings.c $(UIM) uikeys/uikeys.c txrefuse/txrefuse.c $(TXP) -o $@ -lm

# dec glue: a packet's way from the decoder's queue to the links, over a close and an open (sec-fixes-4); its own lines
DECPG_T = $(if $(wildcard $(DECG_SRC)),build/test_dec_glue)
test: run-dec-glue
.PHONY: run-dec-glue
run-dec-glue: $(DECPG_T)
	$(if $(DECPG_T),timeout 300 ./build/test_dec_glue,@echo "dec glue: skipped, no $(DECG_SRC)")
build/test_dec_glue: test/test_dec_glue.c test/glue_cut.awk $(DECG_SRC) $(DECRX) $(OPR) $(ARN) hell/font.inc sstv/sstv.h sstv/sstv_ring.h sstv/sstv_send.h txrefuse/txrefuse.c txrefuse/txrefuse.h meters/vu_open.h | build
	awk -f test/glue_cut.awk -v re='^(struct sstv_send [{]|static (struct sstv_send [*]volatile T;|volatile uint8_t t_|uint8_t t_mode;|int t_port |uint32_t t_arm_ms;|struct [{] uint8_t state; uint16_t want|bool (ssb_now|t_live)[(]|uint8_t sstv_mic_only[(]|void sstv_send_tick[(]void[)]$$)|int Pmr171Sstv_Send[(]|void Pmr171Sstv_TxMsg[(]|uint(8|32)_t Pmr171Sstv_Tx(Audio|Fill)[(]|_Bool Pmr171Sstv_OwnKeyUp[(])' $(DECG_SRC) > build/dec_sstv.c
	awk -f test/glue_cut.awk -v re='^static (void (dec_close|dec_open|push_rec)[(]|const struct decrx_rec [*](kissed|opened);|uint8_t ob[[]|uint16_t obn;|int opass;)' $(DECG_SRC) > build/dec_fns.c
	$(CC) $(CFLAGS) -Isstv -DDECFNS='"$(abspath build/dec_fns.c)"' -DDECSSTV='"$(abspath build/dec_sstv.c)"' test/test_dec_glue.c $(DECRX) $(OPR) $(ARN) txrefuse/txrefuse.c -o $@ -lm

# fmdec: an FM decoder's sound from before the squelch and the tone squelch, the speaker's as it was (aprs-squelch); its own lines
FMD_D   ?= ../uhsdr/mchf-eclipse/drivers
FMD_AD   = $(FMD_D)/audio/audio_driver.c
FMD_FL   = $(FMD_D)/audio/filters/iq_rx_filter_am.c $(FMD_D)/audio/filters/iir_15k_hpf_fm_squelch.c
FMD_SRC  = $(FMD_AD) $(FMD_D)/audio/audio_filter.c $(FMD_FL) $(FMD_D)/pmr171/pmr171_dec_glue.c $(FMD_D)/pmr171/pmr171_aprs_glue.c
FMD_T    = $(if $(wildcard $(FMD_AD)),build/test_fmdec)
FMD_CUT  = goertzel coeffs tap busy demod casefm fmtap mute
test: run-fmdec
.PHONY: run-fmdec
run-fmdec: $(FMD_T)
	$(if $(FMD_T),timeout 900 ./build/test_fmdec,@echo "fmdec: skipped, no $(FMD_AD)")
build/test_fmdec: test/test_fmdec.c test/glue_cut.awk $(FMD_SRC) $(DECRX) hell/font.inc | build
	awk -f test/glue_cut.awk -v re='^(void AudioFilter_(CalcGoertzel|GoertzelInput)|float32_t AudioFilter_GoertzelEnergy)[(]' $(FMD_D)/audio/audio_filter.c > build/fmd_goertzel.c
	(echo '#define IIR_15k_numStages 6'; echo '#define IIR_15k_hpf_numStages 6'; awk -f test/glue_cut.awk -v re='^const (float iq_rx_am_[36]k[06]?_coeffs|arm_iir_lattice_instance_f32 IIR_15k_hpf =[ \t]*$$)' $(FMD_FL)) > build/fmd_coeffs.c
	awk -f test/glue_cut.awk -v re='^(void Pmr171Dec_AudioTap[(]|uint8_t Pmr171Dec_(FmOn|PacketHeard)[(]|.define DEC_LOCK_HOLD_MS|static (uint32_t lock_at|bool lock_held);|static (bool dec_locked|void dec_lock)[(])' $(FMD_D)/pmr171/pmr171_dec_glue.c > build/fmd_tap.c
	awk -f test/glue_cut.awk -v re='^static bool env_busy[(]' $(FMD_D)/pmr171/pmr171_aprs_glue.c > build/fmd_busy.c
	awk '/^\/\/ FM Demodulator parameters/ { p = 1 } p { print } /AudioDriver_DemodFM[(]/ { d = 1 } p && d && /^}/ { exit }' $(FMD_AD) > build/fmd_demod.c
	awk '/^ +case DEMOD_FM:/ { p = 1 } p { print } p && /break;/ { exit }' $(FMD_AD) > build/fmd_casefm.c
	awk '/it is FM - we don.t do any decimation/ { p = 1 } /AudioAgc_RunAgcWdsp/ && p { exit } p { print }' $(FMD_AD) > build/fmd_fmtap.c
	awk '/^ +bool do_mute_output = / { print }' $(FMD_AD) > build/fmd_mute.c
	for f in $(FMD_CUT); do test -s build/fmd_$$f.c || { echo "fmdec: nothing cut for $$f"; exit 1; }; done
	$(CC) $(CFLAGS) -DPMR171_CAT -DPMR171_BOARD $(foreach f,$(FMD_CUT),-D$(shell echo $(f) | tr a-z A-Z)='"$(abspath build/fmd_$(f).c)"') test/test_fmdec.c $(DECRX) -o $@ -lm

# txpeak: AM's peak drive never over SSB's at any compressor setting, OFF limited too (am-level-2); its own lines
TXPK_D  ?= ../uhsdr/mchf-eclipse/drivers
TXPK_TX  = $(TXPK_D)/audio/tx_processor.c
TXPK_SRC = $(TXPK_TX) $(TXPK_D)/audio/audio_management.c $(TXPK_D)/audio/audio_driver.h $(TXPK_D)/audio/filters/iq_tx_filter.c $(TXPK_D)/audio/filters/iq_tx_filter.h $(TXPK_D)/pmr171/pmr171_afx.c
TXPK_T   = $(if $(wildcard $(TXPK_TX)),build/test_txpeak)
TXPK_CUT = levels taps uhsdrlevel comp code branch
test: run-txpeak
.PHONY: run-txpeak
run-txpeak: $(TXPK_T)
	$(if $(TXPK_T),timeout 900 ./build/test_txpeak,@echo "txpeak: skipped, no $(TXPK_TX)")
# iqbal: transmit's I/Q balance (AudioManagement_CalcIqPhaseGainAdjust) through the last stage of transmit (TxProcessor_IqFinalProcessing,
# AudioDriver_IQPhaseAdjust), each cut out whole: held above the last point set, and never over the drive factor, on HF too
IQB_T = $(if $(wildcard $(TXPK_TX)),build/test_iqbal)
test: run-iqbal
.PHONY: run-iqbal
run-iqbal: $(IQB_T)
	$(if $(IQB_T),timeout 300 ./build/test_iqbal,@echo "iqbal: skipped, no $(TXPK_TX)")
build/test_iqbal: build/audio_bits.h test/test_iqbal.c test/glue_cut.awk $(TXPK_TX) $(TXPK_D)/audio/audio_management.c $(TXPK_D)/audio/audio_management.h $(TXPK_D)/audio/audio_driver.c $(TXPK_D)/audio/audio_driver.h | build
	(grep -hE '^#define SCALING_FACTOR_IQ' $(TXPK_D)/audio/audio_driver.h; sed -n '/^#define IQ_BALANCE_OFF/,/^extern freq_adjust_point_t/p' $(TXPK_D)/audio/audio_management.h) > build/iqb_types.c
	awk '/^#define AUDIO_M_IQ_ADJUST_INIT/{p=1} /^void AudioManagement_CalcIqPhaseGainAdjust[(]/{q=1} p{print} q&&/^}/{exit}' $(TXPK_D)/audio/audio_management.c > build/iqb_bal.c
	awk -f test/glue_cut.awk -v re='^(static void AudioDriver_Mix|void AudioDriver_IQPhaseAdjust)[(]' $(TXPK_D)/audio/audio_driver.c > build/iqb_phase.c
	awk -f test/glue_cut.awk -v re='^static void TxProcessor_IqFinalProcessing[(]' $(TXPK_TX) > build/iqb_final.c
	for f in types bal phase final; do test $$(wc -l < build/iqb_$$f.c) -gt 8 || { echo "iqbal: nothing cut for $$f"; exit 1; }; done
	$(CC) $(CFLAGS) -I. -Wno-sign-compare -DPMR171_BOARD $(foreach f,types bal phase final,-DIQB_$(shell echo $(f) | tr a-z A-Z)='"$(abspath build/iqb_$(f).c)"') test/test_iqbal.c -o $@ -lm
build/test_txpeak: build/audio_bits.h test/test_txpeak.c test/glue_cut.awk $(TXPK_SRC) $(AFX) audiofx/audiofx.h $(AMLN) amlin/amlin.h | build
	grep -hE '^#define[[:space:]]+(ALC_|SSB_ALC_GAIN|SSB_GAIN_COMP|AM_|IQ_BUFSZ|AUDIO_DELAY_BUFSIZE|TX_AUDIO_COMPRESSION_)' $(TXPK_D)/audio/audio_driver.h > build/txpk_levels.c
	(grep -hE '^#define.*NUM_TAPS' $(TXPK_D)/audio/filters/iq_tx_filter.h; grep -vE '^[[:space:]]*#include' $(TXPK_D)/audio/filters/iq_tx_filter.c) > build/txpk_taps.c
	awk -f test/glue_cut.awk -v re='^int16_t Pmr171Afx_UhsdrCompLevel[(]' $(TXPK_D)/pmr171/pmr171_afx.c > build/txpk_uhsdrlevel.c
	awk -f test/glue_cut.awk -v re='^(typedef struct AlcParams_s|static const AlcParams alc_params|void AudioManagement_CalcALCDecay[(]|void AudioManagement_CalcTxCompLevel[(])' $(TXPK_D)/audio/audio_management.c > build/txpk_comp.c
	(grep -E '^(#define TX_OWN_|static bool tx_own;)' $(TXPK_TX); awk -f test/glue_cut.awk -v re='^static (void TxProcessor_(VoiceCompressor|PrepareVoice)|bool TxProcessor_(SSB|AM))[(]' $(TXPK_TX)) > build/txpk_code.c
	(echo 'if (0) {}'; awk '/^    else if\(is_ssb\(dmod_mode\)/ { p = 1 } /^    else if\(dmod_mode == DEMOD_FM\)/ { exit } p { print }' $(TXPK_TX)) > build/txpk_branch.c
	for f in $(TXPK_CUT); do test $$(wc -l < build/txpk_$$f.c) -gt 1 || { echo "txpeak: nothing cut for $$f"; exit 1; }; done
	$(CC) $(CFLAGS) -I. -Iaudiofx -DPMR171_CAT -DPMR171_BOARD $(foreach f,$(TXPK_CUT),-DTXPK_$(shell echo $(f) | tr a-z A-Z)='"$(abspath build/txpk_$(f).c)"') -Iamlin -Iwattstab test/test_txpeak.c $(AFX) $(AMLN) -o $@ -lm

# ambench: AM as a bench would read it, each band's readings as the PA; the last over's sound gone at a key-up (am-bench). Its cuts
# besides test_txpeak's; AMB_GD and AMB_FL are this tree's, so TXPK_D alone points it at another tree's modulator
AMB_GD  ?= ../uhsdr/mchf-eclipse/drivers/pmr171
AMB_FL   = $(TXPK_D)/audio/audio_filter.c $(TXPK_D)/audio/filters/iir_2k7_tx_bpf.c
AMB_T    = $(if $(wildcard $(TXPK_TX)),build/test_ambench)
AMB_CUT  = iir state code glue mod
test: run-ambench
.PHONY: run-ambench
run-ambench: $(AMB_T)
	$(if $(AMB_T),timeout 600 ./build/test_ambench ../tools/watts/readings.txt,@echo "ambench: skipped, no $(TXPK_TX)")
build/test_ambench: build/test_txpeak test/test_ambench.c $(AMB_FL) $(AMB_GD)/pmr171_amlin_glue.c $(AMLN) amlin/amlin.h ../tools/watts/readings.txt | build
	grep -vE '^[[:space:]]*#include' $(TXPK_D)/audio/filters/iir_2k7_tx_bpf.c > build/amb_iir.c
	(echo '#define IQ_TX_NUM_TAPS_MAX 201'; grep -E '^#define FIR_TX_HILBERT_STATE_SIZE|^static float +__MCHF_SPECIALMEM +Fir_Tx_Hilbert_State_' $(TXPK_D)/audio/audio_filter.c) > build/amb_state.c
	(grep -E '^(#define TX_OWN_|static bool tx_own;)' $(TXPK_TX); awk -f test/glue_cut.awk -v re='^static (void TxProcessor_VoiceCompressor|bool TxProcessor_AM)[(]' $(TXPK_TX)) > build/amb_code.c
	awk -f test/glue_cut.awk -v re='^static (amlin_map_t|volatile uint8_t|amlin_t) ' $(AMB_GD)/pmr171_amlin_glue.c > build/amb_glue.c
	awk -f test/glue_cut.awk -v re='^void Pmr171AmLin_' $(AMB_GD)/pmr171_amlin_glue.c > build/amb_mod.c
	awk -f test/glue_cut.awk -v re='^(void TxProcessor_PrepareRun|static void TxProcessor_SoundClear)[(].*[^;]$$' $(TXPK_TX) >> build/amb_mod.c
	test $$(grep -rhE 'tx_power_factor[[:space:]]*=[^=]' --include=*.c $(TXPK_D) | wc -l) = 11   # each write of the factor has AM's map made after it (radio_management.c), but for txc_move_run's two: 0 while the carrier is off, then the same drive again, for which the map still holds
	for f in $(AMB_CUT); do test $$(wc -l < build/amb_$$f.c) -gt 1 || { echo "ambench: nothing cut for $$f"; exit 1; }; done
	$(CC) $(CFLAGS) -Iamlin -Iwattstab $(foreach f,levels taps uhsdrlevel comp,-DTXPK_$(shell echo $(f) | tr a-z A-Z)='"$(abspath build/txpk_$(f).c)"') $(foreach f,$(AMB_CUT),-DAMB_$(shell echo $(f) | tr a-z A-Z)='"$(abspath build/amb_$(f).c)"') test/test_ambench.c $(AMLN) -o $@ -lm

# fmdev: FM's deviation on TX, own packet at the code's level and voice as it was (packet-dev); its own lines
FMDV_D  ?= ../uhsdr/mchf-eclipse/drivers
FMDV_TX  = $(FMDV_D)/audio/tx_processor.c
FMDV_GL  = $(FMDV_D)/pmr171/pmr171_aprs_glue.c
FMDV_CFG = $(FMDV_D)/../hardware/uhsdr_board_config.h
FMDV_UI  = $(FMDV_D)/ui/ui_driver.c
FMDV_SRC = $(FMDV_D)/../hardware/uhsdr_board.h $(FMDV_TX) $(FMDV_GL) $(FMDV_GL:.c=.h) $(FMDV_CFG) $(FMDV_UI) $(FMDV_D)/audio/audio_management.c $(FMDV_D)/audio/audio_driver.h $(FMDV_D)/audio/filters/iir_2k7_tx_bpf_fm.c $(FMDV_D)/pmr171/pmr171_afx.c $(wildcard $(FMDV_D)/audio/softdds/*.[ch])
FMDV_T   = $(if $(wildcard $(FMDV_TX)),build/test_fmdev)
FMDV_CUT = bits dds levels taps uhsdrlevel comp glue code branch
FMDV_LIB = packet/afsk.c packet/ax25.c packet/aprs.c $(AFX)
test: run-fmdev
.PHONY: run-fmdev
run-fmdev: $(FMDV_T)
	$(if $(FMDV_T),timeout 900 ./build/test_fmdev,@echo "fmdev: skipped, no $(FMDV_TX)")
build/test_fmdev: test/test_fmdev.c test/glue_cut.awk $(FMDV_SRC) $(FMDV_LIB) packet/afsk.h packet/ax25.h audiofx/audiofx.h | build
	@! grep -nE 'ads\.alc_val[[:space:]]*=[^=]' $(FMDV_UI) || { echo "fmdev: the main loop sets the ALC, which starts in TxProcessor_PrepareRun"; exit 1; }
	(grep -E '^#define USE_32_(IQ|AUDIO)_BITS' $(FMDV_CFG); awk '/^#if  *defined\(USE_32_IQ_BITS\)/ { p = 1 } p { print } /^} AudioSample_t;/ { exit }' $(FMDV_D)/audio/audio_driver.h; awk '/^#ifdef USE_32_AUDIO_BITS/ { p = 1 } p { print } /^#define AUDIO_BIT_SCALE_UP/ { exit }' $(FMDV_D)/audio/audio_driver.h; echo '#define I2S_correctHalfWord(a) (a)') > build/fmdv_bits.c
	(grep -v '^#include' $(FMDV_D)/audio/softdds/dds_table.c; grep '^#define SOFTDDS_ACC_SHIFT' $(FMDV_D)/audio/softdds/softdds.h; awk -f test/glue_cut.awk -v re='^inline (uint32_t|int16_t) softdds_' $(FMDV_D)/audio/softdds/softdds.h | sed 's/^inline/static &/'; awk -f test/glue_cut.awk -v re='^(uint32_t softdds_stepForSampleRate|void softdds_(setFreqDDS|addSingleTone))[(]' $(FMDV_D)/audio/softdds/softdds.c | sed -E 's/^(uint32_t|void)/static &/') > build/fmdv_dds.c
	grep -hE '^#define[[:space:]]+(ALC_|IQ_BUFSZ|AUDIO_DELAY_BUFSIZE|TX_AUDIO_COMPRESSION_|LINE_IN_GAIN_RESCALE|MIC_GAIN_RESCALE|TX_SOURCE_[A-Z]+)' $(FMDV_D)/audio/audio_driver.h $(FMDV_D)/../hardware/uhsdr_board.h > build/fmdv_levels.c
	grep -v '^#include' $(FMDV_D)/audio/filters/iir_2k7_tx_bpf_fm.c > build/fmdv_taps.c
	awk -f test/glue_cut.awk -v re='^int16_t Pmr171Afx_UhsdrCompLevel[(]' $(FMDV_D)/pmr171/pmr171_afx.c > build/fmdv_uhsdrlevel.c
	awk -f test/glue_cut.awk -v re='^(typedef struct AlcParams_s|static const AlcParams alc_params|void AudioManagement_CalcALCDecay[(]|void AudioManagement_CalcTxCompLevel[(])' $(FMDV_D)/audio/audio_management.c > build/fmdv_comp.c
	(grep '^#define APRS_TX_LEVEL' $(FMDV_GL:.c=.h); awk -f test/glue_cut.awk -v re='^(void|bool|int) Pmr171Aprs_TxAudio[(]' $(FMDV_GL)) > build/fmdv_glue.c
	(grep -E '^(#define[[:space:]]+(FM_|TX_LIM_|TX_OWN_)|static bool tx_own;)' $(FMDV_TX); awk -f test/glue_cut.awk -v re='^(static struct$$|static arm_biquad_casd_df1_inst_f32 fm_lpf |(static )?(void TxProcessor_(PrepareRun|LimiterClear|FmLimiter|VoiceCompressor|AudioBufferFill|FilterAudio|PrepareVoice)|inline float32_t TxProcessor_LimiterGain|bool TxProcessor_FM)[(])' $(FMDV_TX)) > build/fmdv_code.c
	(echo 'if (0) {}'; awk '/^    else if\(dmod_mode == DEMOD_FM\)/ { p = 1; print "    else"; next } p { print } p && /^    }$$/ { exit }' $(FMDV_TX)) > build/fmdv_branch.c
	for f in $(FMDV_CUT); do test $$(wc -l < build/fmdv_$$f.c) -gt 1 || { echo "fmdev: nothing cut for $$f"; exit 1; }; done
	$(CC) $(CFLAGS) -Iaudiofx -DPMR171_CAT -DPMR171_BOARD -DFMDV_MOD_INIT="$$(grep -oE 'afsk_mod_init\(&M, &c, [A-Z0-9_.f]+\)' $(FMDV_GL))" $(foreach f,$(FMDV_CUT),-DFMDV_$(shell echo $(f) | tr a-z A-Z)='"$(abspath build/fmdv_$(f).c)"') test/test_fmdev.c $(FMDV_LIB) -o $@ -lm

# the radio's audio and IQ sample types, their scales and the 16-bit conversions, out of the fork's own headers, for
# every test or stub that has samples: an int16 stand-in hid sends 65,536 times too weak (dig-send)
AUDB_H   = ../uhsdr/mchf-eclipse/drivers/audio/audio_driver.h
AUDB_CFG = ../uhsdr/mchf-eclipse/hardware/uhsdr_board_config.h
build/audio_bits.h: $(wildcard $(AUDB_H) $(AUDB_CFG)) | build
	(echo '#pragma once'; echo '#include <stdint.h>'; echo '#undef __packed'; echo '#define __packed'; grep -E '^#define USE_32_(IQ|AUDIO)_BITS' $(AUDB_CFG); awk '/^#if  *defined\(USE_32_IQ_BITS\)/ { p = 1 } p { print } /^} IqSample_t;/ { exit }' $(AUDB_H); awk '/^#ifdef USE_32_IQ_BITS/ { p = 1 } p && !/^ *static/ { print } p && /^ *static/ { sub(/static/, "static __attribute__((unused))"); print } p && /^#endif/ && ++e == 3 { exit }' $(AUDB_H)) > $@.tmp
	grep -q '} AudioSample_t;' $@.tmp && grep -q 'I2S_Int16_2_AudioSample' $@.tmp && grep -q 'AUDIO_BIT_SCALE_UP' $@.tmp && mv $@.tmp $@

# digsend: our own FT8, FT4, JS8, SSTV and Olivia sends at the level USB audio of the same tones goes out (dig-send); its own lines
DSND_D  ?= ../uhsdr/mchf-eclipse/drivers
DSND_TX  = $(DSND_D)/audio/tx_processor.c
DSND_P   = $(DSND_D)/pmr171
DSND_FIL = $(addprefix $(DSND_D)/audio/filters/,iir_2k7_tx_bpf.c iir_2k7_tx_bpf_fm.c iq_tx_filter.h iq_tx_filter.c)
DSND_SRC = $(DSND_TX) $(DSND_TX:.c=.h) $(DSND_FIL) $(DSND_D)/../hardware/uhsdr_board.h $(DSND_D)/audio/audio_driver.h $(DSND_D)/audio/audio_management.c $(wildcard $(DSND_D)/audio/softdds/*.[ch]) $(DSND_D)/usb/app/usbd_audio_if.c $(addprefix $(DSND_P)/,pmr171_aprs_glue.h pmr171_afx.c pmr171_ft8_glue.c pmr171_js8_glue.c pmr171_dec_glue.c pmr171_olivia_glue.c pmr171_hell_glue.c)
DSND_T   = $(if $(wildcard $(DSND_TX)),build/test_digsend)
DSND_CUT = ceil levels taps dds comp usb txp ft8 js8 sstv olv hell
DSND_LIB = $(ARN) sbflip/sbflip.c $(HELL) $(FX) $(FTL_OBJ) $(JS8) $(JS8_TAB) $(OLV) $(RSM) sstv/sstv.c
test: run-digsend
.PHONY: run-digsend run-digsend-1 run-digsend-2 run-digsend-3 run-digsend-4
# four parts side by side: whole it takes 95 s of processor, and over 300 on a machine busy with other work
run-digsend: run-digsend-1 run-digsend-2 run-digsend-3 run-digsend-4
run-digsend-1 run-digsend-2 run-digsend-3 run-digsend-4: run-digsend-%: $(DSND_T)
	$(if $(DSND_T),timeout 900 ./build/test_digsend --part $*,@echo "digsend: skipped, no $(DSND_TX)")
build/test_digsend: test/test_digsend.c wattset/drivewin.c wattset/drivewin.h $(EEC) test/glue_cut.awk build/audio_bits.h $(DSND_SRC) $(DSND_LIB) $(FX_H) js8/js8.h olivia/olivia.h sstv/sstv.h rsmp/rsmp.h | build
	@! grep -nE '^[^/]*}[[:space:]]*(AudioSample_t|IqSample_t);' test/*.c test/*_stub/*.h || { echo "digsend: a test makes its own sample type; include build/audio_bits.h"; exit 1; }
	grep -hE '^#define[[:space:]]+(ALC_|SSB_|AM_|FM_ALC|IQ_BUFSZ|AUDIO_DELAY_BUFSIZE|TX_AUDIO_COMPRESSION_|LINE_IN_GAIN_RESCALE|MIC_GAIN_RESCALE|TX_POWER_FACTOR_MAX_INTERNAL|TX_SOURCE_[A-Z]+)' $(DSND_D)/audio/audio_driver.h $(DSND_D)/../hardware/uhsdr_board.h > build/dsnd_levels.c
	(grep -hE '^#define.*NUM_TAPS' $(DSND_D)/audio/filters/iq_tx_filter.h; grep -hvE '^[[:space:]]*#include' $(filter %.c,$(DSND_FIL))) > build/dsnd_taps.c
	(grep -v '^#include' $(DSND_D)/audio/softdds/dds_table.c; grep '^#define SOFTDDS_ACC_SHIFT' $(DSND_D)/audio/softdds/softdds.h; awk -f test/glue_cut.awk -v re='^inline (uint32_t|int16_t) softdds_' $(DSND_D)/audio/softdds/softdds.h | sed 's/^inline/static &/'; grep -v '^#include' $(DSND_D)/audio/softdds/softdds.c) > build/dsnd_dds.c
	(awk -f test/glue_cut.awk -v re='^int16_t Pmr171Afx_UhsdrCompLevel[(]' $(DSND_P)/pmr171_afx.c; awk -f test/glue_cut.awk -v re='^(typedef struct AlcParams_s|static const AlcParams alc_params|void AudioManagement_CalcALCDecay[(]|void AudioManagement_CalcTxCompLevel[(])' $(DSND_D)/audio/audio_management.c) > build/dsnd_comp.c
	(grep '^#define USB_AUDIO_OUT_' $(DSND_D)/usb/app/usbd_audio_if.c; awk -f test/glue_cut.awk -v re='^(static volatile (int16_t out_buffer[[]|uint16_t out_buffer_)|static void audio_out_(put_buffer|buffer_pop_pkt)[(]|uint16_t audio_out_buffer_fill[(]|volatile int16_t[*] audio_out_buffer_next_pkt[(]|void UsbdAudio_(FillTxBuffer|TxRest)[(])' $(DSND_D)/usb/app/usbd_audio_if.c) > build/dsnd_usb.c
	(grep '^#define APRS_TX_LEVEL' $(DSND_P)/pmr171_aprs_glue.h; grep -vE '^[[:space:]]*#include' $(DSND_TX)) > build/dsnd_txp.c
	grep -E '^(#define TX_CEILING_VOICE|extern volatile float32_t tx_voice_ceiling)' $(DSND_TX:.c=.h) > build/dsnd_ceil.c
	(grep '^#define FT8_TX_LEVEL' $(DSND_P)/pmr171_ft8_glue.c; awk -f test/glue_cut.awk -v re='^int Pmr171Ft8_TxAudio[(]' $(DSND_P)/pmr171_ft8_glue.c) > build/dsnd_ft8.c
	awk -f test/glue_cut.awk -v re='^uint(8|32)_t Pmr171Js8_Tx(Audio|Fill)[(]' $(DSND_P)/pmr171_js8_glue.c > build/dsnd_js8.c
	awk -f test/glue_cut.awk -v re='^uint(8|32)_t Pmr171Sstv_Tx(Audio|Fill)[(]' $(DSND_P)/pmr171_dec_glue.c > build/dsnd_sstv.c
	awk -f test/glue_cut.awk -v re='^uint(8|32)_t Pmr171Olivia_Tx(Audio|Fill)[(]' $(DSND_P)/pmr171_olivia_glue.c > build/dsnd_olv.c
	awk -f test/glue_cut.awk -v re='^uint(8|32)_t Pmr171Hell_Tx(Audio|Fill)[(]' $(DSND_P)/pmr171_hell_glue.c > build/dsnd_hell.c
	for f in $(DSND_CUT); do test $$(wc -l < build/dsnd_$$f.c) -gt 1 || { echo "digsend: nothing cut for $$f"; exit 1; }; done
	$(CC) $(CFLAGS) -O3 -I. -Iaudiofx -Ift8 -Ijs8 -Iolivia -Irsmp -Isstv -Iarena -DPMR171_CAT -DPMR171_BOARD -DUI_BRD_OVI40 $(foreach f,$(DSND_CUT),-DDSND_$(shell echo $(f) | tr a-z A-Z)='"$(abspath build/dsnd_$(f).c)"') test/test_digsend.c -Iwattset wattset/drivewin.c $(filter %.c %.o,$(DSND_LIB)) -o $@ -lm

# digitx: plain DIGI, an app's audio in DIG-U or DIG-L, and its TUNE (digi-tx); test_digsend's stubs and cuts; its own lines
DGTX_T = $(if $(wildcard $(DSND_TX)),build/test_digitx)
test: run-digitx
.PHONY: run-digitx
run-digitx: $(DGTX_T)
	$(if $(DGTX_T),timeout 900 ./build/test_digitx,@echo "digitx: skipped, no $(DSND_TX)")
build/test_digitx: test/test_digitx.c build/test_digsend $(DSND_D)/audio/audio_management.c $(DSND_D)/../hardware/uhsdr_board.h | build
	(grep -hE '^[[:space:]]*#define[[:space:]]+(SSB_TUNE_FREQ|CW_SIDETONE_FREQ_DEFAULT)[[:space:]]' $(DSND_D)/../hardware/uhsdr_board.h; awk -f test/glue_cut.awk -v re='^void AudioManagement_SetSidetoneForDemodMode[(]' $(DSND_D)/audio/audio_management.c) > build/dgtx_tone.c
	grep -q SSB_TUNE_FREQ+1200 build/dgtx_tone.c && grep -qE 'define[[:space:]]+SSB_TUNE_FREQ' build/dgtx_tone.c && grep -q 'define CW_SIDETONE_FREQ_DEFAULT' build/dgtx_tone.c
	$(CC) $(CFLAGS) -O3 -I. -Itest -Iaudiofx -Ift8 -Ijs8 -Iolivia -Irsmp -Isstv -Iarena -DPMR171_CAT -DPMR171_BOARD -DUI_BRD_OVI40 -DDGTX_TONE='"$(abspath build/dgtx_tone.c)"' $(foreach f,$(DSND_CUT),-DDSND_$(shell echo $(f) | tr a-z A-Z)='"$(abspath build/dsnd_$(f).c)"') -ffunction-sections -Wl,--gc-sections test/test_digitx.c -Iwattset wattset/drivewin.c $(filter %.c %.o,$(DSND_LIB)) -o $@ -lm

# digisrc: plain DIGI never opens the microphone (digi-usb): codec.c's key-up and radio_management.c's mute times, cut out;
# the choice of the source (TX_SOURCE_NOW) is uhsdr_board.h's own line. The setting's row and store keep the user's choice
DSRC_U = ../uhsdr/mchf-eclipse
DSRC_C = $(DSRC_U)/drivers/audio/codec/codec.c
DSRC_T = $(if $(wildcard $(DSRC_C)),build/test_digisrc)
build/tx_source.h: $(wildcard $(DSRC_U)/hardware/uhsdr_board.h) | build
	grep -E '^#define TX_SOURCE_(SET|NOW|PICTURE) ' $< > $@
test: run-digisrc
.PHONY: run-digisrc
run-digisrc: $(DSRC_T)
	$(if $(DSRC_T),timeout 300 ./build/test_digisrc,@echo "digisrc: skipped, no $(DSRC_C)")
build/test_digisrc: test/test_digisrc.c test/glue_cut.awk build/tx_source.h $(DSRC_C) $(DSRC_U)/drivers/ui/radio_management.c $(DSRC_U)/drivers/pmr171/pmr171_uiapps_glue.c $(DSRC_U)/drivers/ui/ui_configuration.c | build
	@! grep -n 'ts.tx_audio_source [!=]= ' $(DSRC_C) || { echo "digisrc: codec.c asks the setting, not the source in use (TX_SOURCE_NOW)"; exit 1; }
	@! grep -nE 'TX_SOURCE_(SET|NOW)' $(DSRC_U)/drivers/pmr171/pmr171_uiapps_glue.c $(DSRC_U)/drivers/ui/ui_configuration.c || { echo "digisrc: the setting's row and store keep the user's choice"; exit 1; }
	(grep -E '^#define[[:space:]]+TX_AUDIO_' $(DSRC_U)/hardware/uhsdr_board.h; cat build/tx_source.h; grep -E '^#define W8731_' $(DSRC_C); awk -f test/glue_cut.awk -v re='^(void Codec_(SwitchMicTxRxMode|PrepareTx|SwitchTxRxMode)|static bool is_microphone_active)[(]' $(DSRC_C)) > build/dsrc_codec.c
	awk '/uint32_t input_mute_time = 0/{p=1} p{print} p&&/input_mute_time = [(]input_mute_time > /{e=1; exit} END{exit !e}' $(DSRC_U)/drivers/ui/radio_management.c > build/dsrc_mute.c
	$(CC) $(CFLAGS) -DDSRC_CODEC='"$(abspath build/dsrc_codec.c)"' -DDSRC_MUTE='"$(abspath build/dsrc_mute.c)"' test/test_digisrc.c -o $@

# hop glue: a sync burst's tag checked with interrupts on, the clock's update with them off (sec-fixes-4); its own lines
HOPG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_hop_glue.c
HOPG_T = $(if $(wildcard $(HOPG_SRC)),build/test_hop_glue)
test: run-hop-glue
.PHONY: run-hop-glue
run-hop-glue: $(HOPG_T)
	$(if $(HOPG_T),timeout 300 ./build/test_hop_glue,@echo "hop glue: skipped, no $(HOPG_SRC)")
build/test_hop_glue: test/test_hop_glue.c test/glue_cut.awk $(HOPG_SRC) $(dir $(HOPG_SRC))pmr171_chanui_glue.c $(HSY) hop/hopsync.h $(HOP) hop/hop.h $(HRN) hop/hoprun.h $(CRY) crypt/crypt.h packet/ax25.c packet/ax25.h $(TXP) $(EXP) $(RFP) $(RX4) $(TXPR) $(TXSW) $(MONO_OBJ) | build
	awk -f test/glue_cut.awk -v re='^void Pmr171Hop_(FrameRx|Changed)[(]|^static void (path_to|stop)[(]|^static uint32_t chan_hz[(]|^uint32_t Pmr171ChanUi_RxHz[(]' $(dir $(HOPG_SRC))pmr171_chanui_glue.c $(HOPG_SRC) > build/hop_fns.c
	$(CC) $(CFLAGS) -Ihop -Icrypt -Ikeyslot $(MONO_INC) -DHOPFNS='"$(abspath build/hop_fns.c)"' $(filter-out $(HSY) $(HOPG_SRC) %/pmr171_chanui_glue.c,$(filter %.c %.o,$^)) -o $@

# pttend: how an over ends, whoever keyed it: the PTT handler, its requests and each release's own code, cut out of the
# fork's text (test_pttend.c)
FT_T = $(if $(wildcard $(RM_SRC)),build/test_pttend)
FT_D = build/pttend
FT_INC = $(foreach f,rm drv cat app move check power bt kbd,-DFT_$(shell echo $(f) | tr a-z A-Z)='"$(abspath $(FT_D)/$(f).c)"') -DFT_RMH='"$(abspath $(FT_D)/rm.h)"'
FT_CC = $(CC) $(CFLAGS) -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter $(FT_INC)
FT_C = $(sort $(BTM) opctl/opctl.c test/pttover_guard.c $(TXP) txprotect/txprotect.c $(PTTP) txrefuse/txrefuse.c)
test: run-pttend
.PHONY: run-pttend
run-pttend: $(FT_T)
	$(if $(FT_T),timeout 600 ./build/test_pttend,@echo "pttend: skipped, no $(RM_SRC)")
build/test_pttend: test/test_pttend.c $(FT_C) opctl/opctl.h $(RM_SRC) $(CATG_SRC) $(CATDRV_SRC) $(FT817_SRC) $(DSND_D)/pmr171/pmr171_oproto_glue.c $(DSND_D)/pmr171/pmr171_bt_glue.c $(DSND_D)/pmr171/pmr171_usbkbd_glue.c $(DSND_D)/ui/ui_driver.c btmod/btmod.h tools/txmove_cut.awk | build
	@mkdir -p $(FT_D)
	awk -v f="$(abspath $(RM_SRC))" -f tools/txmove_cut.awk $(RM_SRC) > $(FT_D)/move.c
	awk '/^void RadioManagement_Pmr171TxRecheck\(/{p=1} p{print} p&&/^}/{exit}' $(RM_SRC) > $(FT_D)/check.c
	{ tr -d '\r' < $(DSND_D)/ui/ui_driver.c | awk '/^static volatile bool ui_cat_power_off;|^void UiDriver_PowerOffRequest\(void\) \{/{print} /const bool off_key = Pmr171Power_Poll\(\);/{p=1; print "static void power_pass(void) {"} p&&/^#endif/{print "}"; exit} p{print}'; } > $(FT_D)/power.c
	awk '/^static uint8_t started, keyed,/{print} /^static void ptt\(void \*u, int on\)/{p=1} p{print} p&&/^}/{p=0} /^static int in_tx\(void/{print}' $(DSND_D)/pmr171/pmr171_bt_glue.c > $(FT_D)/bt.c
	awk '/^static void stop_any\(void\)/{p=1} p{print} p&&/^}/{exit}' $(DSND_D)/pmr171/pmr171_usbkbd_glue.c > $(FT_D)/kbd.c
	awk '/^static volatile bool kbd_tx; [/][/] below/{print} /^const int32_t ptt_debounce_time/||(!h&&/^static (bool tx_refused|volatile uint32_t tx_offs);/){print} /^(static )?(void|bool) RadioManagement_(KeyboardStop|Request_(TxOn|TxOnLine|TxOnCat|TxOnPaddle|TxOff|TxOffCmd))\([^;]*$$/{p=1} /^#define PTT_BREAK_IDLE/{h=1} /^void RadioManagement_HandlePttOnOff/{h=2} p||h{print} p&&/^}/{p=0} h==2&&/^}/{h=0}' $(RM_SRC) > $(FT_D)/rm.c
	sed -n 's/^\(\(void\|bool\) RadioManagement_[A-Za-z_]*([^;]*)\)$$/\1;/p' $(FT_D)/rm.c | sed 's/()/(void)/' > $(FT_D)/rm.h
	awk '/^(static )?(void|bool) (CatDriver_CatEnableTX|CatDriver_PttOnCommand|CatDriver_CatPttActive|CatDriver_PTTKeyChangedState)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(CATDRV_SRC) > $(FT_D)/drv.c
	{ echo "static void rts_poll(void) {"; awk '/handle emulated serial PTT Pin/{p=1} p&&/^#endif/{exit} p{print}' $(CATDRV_SRC); echo "}"; } >> $(FT_D)/drv.c
	{ echo "static void ft817_cmd(uint8_t cmd, uint8_t *resp) { int bc = 0; switch (cmd) {"; awk '/^        case FT817_(PTT_ON|PTT_OFF|READ_TX_STATE|PTT_STATE):/{p=1} /^        case FT817_(PWR_ON|A7|READ_RX_STATE|NOOP):/{p=0} p{print}' $(CATDRV_SRC); echo "} (void)bc; }"; } >> $(FT_D)/drv.c
	awk '/^void Ft817Cat_DropPtt\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(FT817_SRC) > $(FT_D)/cat.c
	awk '/^(static )?(void|uhsdr_bool) (glue_set_ptt|glue_ptt_cmd|cat_link_gone|CatDriver_CatPttActive|CatDriver_DropPtt)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0} /^void Pmr171Cat_Ft817Released\(void\) \{/{print}' $(CATG_SRC) >> $(FT_D)/cat.c
	awk '/^static (void|bool) (radio|run|key_in|vox_stop|ctl_msg)\([^;]*$$/{p=1} p{print} p&&/^}/{p=0}' $(DSND_D)/pmr171/pmr171_oproto_glue.c > $(FT_D)/app.c
	$(FT_CC) test/test_pttend.c $(FT_C) -o $@ -lm

# voicelim: voice peaks held to tx_voice_ceiling without splatter (voice-limiter); test_digsend's stubs and cuts;
# its own lines
VLIM_T = $(if $(wildcard $(DSND_TX)),build/test_voicelim)
test: run-voicelim
.PHONY: run-voicelim
run-voicelim: $(VLIM_T)
	$(if $(VLIM_T),timeout 900 ./build/test_voicelim,@echo "voicelim: skipped, no $(DSND_TX)")
build/test_voicelim: test/test_voicelim.c txcarrier/txcarrier.c $(TXSW) build/test_digsend $(AFX) $(AMLN) $(DSND_P)/pmr171_afx.c | build
	awk '/^struct eq_bank/ { p = 1 } /UHSDR.s level, 0/ { exit } p { print }' $(DSND_P)/pmr171_afx.c > build/vlim_afx.c && grep -q Pmr171Afx_TxRest build/vlim_afx.c
	$(CC) $(CFLAGS) -O3 -I. -Itest -Iaudiofx -Ift8 -Ijs8 -Iolivia -Irsmp -Isstv -Iarena -I$(DSND_P) -DVOICELIM -DPMR171_CAT -DPMR171_BOARD -DUI_BRD_OVI40 -DDSND_AFX='"$(abspath build/vlim_afx.c)"' $(foreach f,$(DSND_CUT),-DDSND_$(shell echo $(f) | tr a-z A-Z)='"$(abspath build/dsnd_$(f).c)"') -Iamlin -Iwattstab -Itxcarrier -ffunction-sections -Wl,--gc-sections test/test_voicelim.c txcarrier/txcarrier.c $(TXSW) $(filter %.c %.o,$(DSND_LIB)) $(AFX) $(AMLN) -o $@ -lm

# rsmp: the resampler between the decoders' tap and Olivia (olivia-glue); its own lines
test: run-rsmp
check: check-rsmp
.PHONY: run-rsmp check-rsmp
run-rsmp: build/test_rsmp
	timeout 900 ./build/test_rsmp
check-rsmp:
	$(CC) $(CFLAGS) -Irsmp -Iolivia -fsyntax-only $(RSM) test/test_rsmp.c
build/test_rsmp: $(ARN) $(OLV) $(RSM) rsmp/rsmp.h olivia/olivia.h test/test_rsmp.c | build
	$(CC) $(CFLAGS) -Irsmp -Iolivia $(filter %.c,$^) -lm -o $@

# fwwriter: the serial update's writer core, against a fake flash (docs/serial-update.md §6 job 1)
FWW      = fwwriter/fwwriter.c
test: run-fwwriter
check: check-fwwriter
.PHONY: run-fwwriter check-fwwriter
run-fwwriter: build/test_fwwriter
	timeout 900 ./build/test_fwwriter
check-fwwriter:
	$(CC) $(CFLAGS) -Ifwwriter -fsyntax-only $(FWW) test/test_fwwriter.c
build/test_fwwriter: $(FWW) fwwriter/fwwriter.h test/test_fwwriter.c | build
	$(CC) $(CFLAGS) -Ifwwriter $(filter %.c,$^) -o $@
# fwprog: the writer program's frame dispatch, against fake links and a fake flash (docs/serial-update.md §6 job 3)
test: run-fwprog
.PHONY: run-fwprog
run-fwprog: build/test_fwprog
	timeout 900 ./build/test_fwprog
FWPM_SRC ?= $(dir $(OPG_SRC))fwprog/fwprog_main.c
build/test_fwprog: $(FWW) fwwriter/fwprog.c $(OPR) fwwriter/fwwriter.h fwwriter/fwprog.h test/test_fwprog.c $(FWPM_SRC) | build
	awk '/^static char \*put_[us]\(|^static void show\(void\)/{p=1} p{print} p&&/^}|^static .*} *$$/{p=0}' $(FWPM_SRC) > build/fwprog_show.c
	@tr -d '\n' < $(FWPM_SRC) | grep -q 'if (!rescue) { *fpr_update_adc(); *P.supply = supply_cb;[^;]*(void)fwp_start_handoff(&P, h); *}' || { echo "fwprog: its main must start the hand-off, with the battery read for a later one"; exit 1; }
	$(CC) $(CFLAGS) -Ifwwriter -DSHOW='"$(abspath build/fwprog_show.c)"' $(filter-out $(FWPM_SRC),$(filter %.c,$^)) -o $@

# the writer program's own flash driver, cut from fwprog_main.c: never sectors 0 or 12-15, in any mode. The program's I2C
# goes through expander.c alone (the grep), which addresses only the expanders: never the serial EEPROM
test: run-fwprog-flash
.PHONY: run-fwprog-flash
FWPF_DIR ?= $(dir $(OPG_SRC))fwprog
run-fwprog-flash: $(if $(wildcard $(FWPF_DIR)/fwprog_main.c),build/test_fwprog_flash)
	$(if $(wildcard $(FWPF_DIR)/fwprog_main.c),timeout 300 ./build/test_fwprog_flash,@echo "fwprog's flash driver: skipped, no $(FWPF_DIR)")
build/test_fwprog_flash: test/test_fwprog_flash.c $(FWPF_DIR)/fwprog_main.c $(FWW) fwwriter/fwwriter.h | build
	! grep -nE 'softi2c_(write|read)|[Ee]eprom|EEPROM' $(FWPF_DIR)/*.c $(FWPF_DIR)/*.h
	awk '/^\/\* ---- the flash driver/{p=1} /^static int fw_flash_hw_read/{exit} p{print}' $(FWPF_DIR)/fwprog_main.c > build/fwprog_flash.c
	$(CC) $(CFLAGS) -Wno-int-to-pointer-cast -Ifwwriter -DDRIVER='"$(abspath build/fwprog_flash.c)"' $(FWW) test/test_fwprog_flash.c -o $@

# rxlines (rx-lines): the receive chip's lines at rest from our first step, and in each path that ends in a stop or a wait
test: run-rxlines
.PHONY: run-rxlines
run-rxlines: build/test_rxlines
	./build/test_rxlines
RXL_FORK ?= ../uhsdr/mchf-eclipse
RXL_TEXT = $(addprefix $(RXL_FORK)/,basesw/ovi40-h7/Src/main.c hardware/uhsdr_board.c drivers/pmr171/pmr171_fwprog.c drivers/pmr171/pmr171_fault.c \
	drivers/pmr171/pmr171_boot_test.c drivers/pmr171/pmr171_boot_pins.h drivers/pmr171/pmr171_pll_glue.c drivers/pmr171/fwprog/fwprog_main.c \
	drivers/pmr171/fwprog/fwprog_rescue.c)
build/test_rxlines: test/test_rxlines.c $(wildcard test/rxlines_stub/*.h) spipll/rxlines.h $(RXL_FORK)/drivers/pmr171/pmr171_rxlines_glue.c $(RXL_TEXT) | build
	cp $(RXL_FORK)/drivers/pmr171/pmr171_rxlines_glue.c build/rxlines_src.c
	$(CC) $(CFLAGS) -Itest/rxlines_stub -I$(RXL_FORK)/drivers/pmr171 -DFORK='"$(RXL_FORK)"' -DGLUE='"$(abspath build/rxlines_src.c)"' test/test_rxlines.c -o $@

# fwrescue (boot-rescue): the start count, the rescue screen's words, the writer opened with no update
test: run-fwrescue
.PHONY: run-fwrescue
run-fwrescue: build/test_fwrescue
	timeout 900 ./build/test_fwrescue
FWR_LCD ?= ../uhsdr/mchf-eclipse/drivers/pmr171/fwprog/fwprog_lcd.c
build/test_fwrescue: $(FWW) fwwriter/fwprog.c fwwriter/fwrescue.c $(OPR) fwwriter/fwwriter.h fwwriter/fwprog.h fwwriter/fwrescue.h \
		fwwriter/startcount.h fwwriter/keepram.h fwwriter/fwrescue_pins.h fwwriter/fw_handoff.h spipll/rxlines.h txswitch/txswitch.c test/test_fwrescue.c | build
	$(CC) $(CFLAGS) -Ifwwriter -Itxswitch -DLCD_SRC='"$(FWR_LCD)"' -DWRITER_DIR='"$(dir $(FWR_LCD))"' $(filter %.c,$^) -o $@

# dspctl (dsp-fix): the DSP key's states behind the panel's on/off rows, and the NB's level when it comes on
DSPC = dspctl/dspctl.c
test: run-dspctl
check: check-dspctl
.PHONY: run-dspctl check-dspctl
run-dspctl: build/test_dspctl
	./build/test_dspctl
check-dspctl:
	$(CC) $(CFLAGS) -Idspctl -fsyntax-only $(DSPC)
build/test_dspctl: $(DSPC) dspctl/dspctl.h test/test_dspctl.c | build
	$(CC) $(CFLAGS) -Idspctl $(filter %.c,$^) -o $@

# flash-fonts: the antialiased text, the two packed fonts against their plain tables; the packer's own test, and
# that the packed file is the one it makes from the plain tables
FNT      = $(dir $(ST_FONT))
run-font: build/test_font
	python3 -I ../tools/fonts/test_pack_big_fonts.py
	python3 -I ../tools/fonts/pack_big_fonts.py --check
	./build/test_font
test: run-font
.PHONY: run-font
build/test_font: $(FNT)pmr171_font.c $(FNT)pmr171_font.h $(FNT)pmr171_font_tables.c $(FNT)pmr171_font_tables.h $(FNT)pmr171_font_big.c test/test_font.c test/font_stub/uhsdr_board.h test/font_stub/ui_lcd_hy28.h | build
	$(CC) $(CFLAGS) -DP171_FONT_RAW -Itest/font_stub -I$(FNT) $(filter %.c,$^) -o $@

# scope-model: the main view's scope and waterfall as numbers (purge D7, step 1)
SCOPE    = scope/scope.c
test: run-scope
check: check-scope
.PHONY: run-scope check-scope
run-scope: build/test_scope
	timeout 300 ./build/test_scope
check-scope:
	$(CC) $(CFLAGS) -Iscope -fsyntax-only $(SCOPE)
build/test_scope: $(SCOPE) scope/scope.h $(MV) test/test_scope.c | build
	$(CC) $(CFLAGS) -Iscope $(SCOPE) $(MV) test/test_scope.c -o $@ -lm

# aprsapp (app-aprs): the APRS app's station table, message store, distance and bearing and texts, and a
# received frame filed (over packet's APRS and AX.25). Its own lines, so test and check gain it.
AAP      = aprsapp/aprsapp.c aprsapp/aprsapp_rx.c
test: run-aprsapp
check: check-aprsapp
.PHONY: run-aprsapp check-aprsapp
run-aprsapp: build/test_aprsapp
	./build/test_aprsapp
check-aprsapp:
	$(CC) $(CFLAGS) -Iaprsapp -fsyntax-only $(AAP)
build/test_aprsapp: $(AAP) aprsapp/aprsapp.h aprsapp/aprsapp_rx.h packet/aprs.c packet/ax25.c test/test_aprsapp.c | build
	$(CC) $(CFLAGS) -Iaprsapp $(filter %.c,$^) -o $@ -lm

# norflash (nor-flash): the read-only SPI NOR core, its guard list, SFDP and JEDEC sizes, chunked reads
NORF     = norflash/norflash.c
test: run-norflash
check: check-norflash
.PHONY: run-norflash check-norflash
run-norflash: build/test_norflash
	./build/test_norflash
check-norflash:
	$(CC) $(CFLAGS) -Inorflash -fsyntax-only $(NORF)
build/test_norflash: $(NORF) norflash/norflash.h test/test_norflash.c | build
	$(CC) $(CFLAGS) -Inorflash $(filter %.c,$^) -o $@

# trip-push: the fork's refusal glue and the protection glue's trip branch (uhsdr/, gitignored): skipped when they aren't there
TXRG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txrefuse_glue.c
TXPRG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txprotect_glue.c
TXRG_T = $(if $(and $(wildcard $(TXRG_SRC)),$(wildcard $(TXPRG_SRC))),build/test_txrefuse_glue)
test: run-txrglue
.PHONY: run-txrglue
run-txrglue: $(TXRG_T)
	$(if $(TXRG_T),timeout 300 ./build/test_txrefuse_glue,@echo "txrefuse glue: skipped, no $(TXRG_SRC)")
build/txtrip_frag.c: $(TXPRG_SRC) | build
	awk '/^    if \(out\.tripped != TXPR_OK\)$$/{p=1} p{print} p&&/^    }$$/{exit}' $< > $@
build/test_txrefuse_glue: test/test_txrefuse_glue.c $(wildcard test/txrglue_stub/*.h) $(TXRG_SRC) build/txtrip_frag.c txrefuse/txrefuse.c | build
	@test "$$(grep -c 'pmr171_txpr_trip_count++' build/txtrip_frag.c)" = 1 || { echo "txrefuse glue: the trip branch not found in $(TXPRG_SRC)"; exit 1; }
	cp $(TXRG_SRC) build/txrg_src.c
	$(CC) $(CFLAGS) -DPMR171_CAT -Itest/txrglue_stub -I$(dir $(TXRG_SRC)) -DGLUE_SRC='"$(abspath build/txrg_src.c)"' -DTRIP_FRAG='"$(abspath build/txtrip_frag.c)"' test/test_txrefuse_glue.c txrefuse/txrefuse.c -o $@

# refusal-ends-send: a refused key request ends the CW text, keyer macro or RTTY/PSK send that asked (the refusal
# glue's Note, and the keyed move's unkey), so it can't key by itself once the condition clears: cw_gen.c's buffer
# reader and abort and ChangeFrequency's keyed block cut out of the fork's text, the refusal glue as it is
RSND_CW ?= ../uhsdr/mchf-eclipse/drivers/audio/cw/cw_gen.c
RSND_T = $(if $(and $(wildcard $(TXRG_SRC)),$(wildcard $(RSND_CW)),$(wildcard $(RM_SRC))),build/test_refusal_send)
test: run-refusal-send
.PHONY: run-refusal-send
run-refusal-send: $(RSND_T)
	$(if $(RSND_T),timeout 300 ./build/test_refusal_send,@echo "refusal-send: skipped, no $(RSND_CW)")
build/test_refusal_send: test/test_refusal_send.c $(wildcard test/txrglue_stub/*.h) $(TXRG_SRC) $(RSND_CW) $(RM_SRC) txrefuse/txrefuse.c | build
	awk '/^static void CwGen_CheckDigiBufferState\(void\)$$/{p=1} p{print} p&&/^}$$/{exit}' $(RSND_CW) > build/rsnd_cw.c
	awk '/^void CwGen_AbortSending\(void\)$$/{p=1} p{print} p&&/^}$$/{exit}' $(RSND_CW) >> build/rsnd_cw.c
	awk '/^bool RadioManagement_ChangeFrequency\(/{f=1} f&&/^    if \(txrx_mode == TRX_MODE_TX\)$$/{p=1} p{print} p&&/^    }$$/{exit}' $(RM_SRC) > build/rsnd_move.c
	@test "$$(grep -c RadioManagement_Request_TxOn build/rsnd_cw.c)" = 1 && test "$$(grep -c DigiModes_TxBufferReset build/rsnd_cw.c)" = 1 || { echo "refusal-send: cw_gen's text not found in $(RSND_CW)"; exit 1; }
	@test "$$(grep -c Pmr171TxCarrier_MoveRefused build/rsnd_move.c)" = 1 || { echo "refusal-send: the keyed move's text not found in $(RM_SRC)"; exit 1; }
	cp $(TXRG_SRC) build/rsnd_glue.c
	$(CC) $(CFLAGS) -DPMR171_CAT -Itest/txrglue_stub -I$(dir $(TXRG_SRC)) -DGLUE_SRC='"$(abspath build/rsnd_glue.c)"' -DCW_FRAG='"$(abspath build/rsnd_cw.c)"' -DMOVE_FRAG='"$(abspath build/rsnd_move.c)"' test/test_refusal_send.c txrefuse/txrefuse.c -o $@

# nor-flash-3: the fork's BK4819 glue (uhsdr/, gitignored) over the bk4819 core: skipped when it isn't there
# the fork's tx-carrier glue (uhsdr/, gitignored), its hardware calls stubbed: skipped when it isn't there (tx-carrier-2)
TXCG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txcarrier_glue.c
TXCG_INC ?= $(dir $(TXCG_SRC))
TXCG_T = $(if $(wildcard $(TXCG_SRC)),build/test_txc_glue)
test: run-txcglue
.PHONY: run-txcglue
run-txcglue: $(TXCG_T)
	$(if $(TXCG_T),timeout 300 ./build/test_txc_glue,@echo "txc glue: skipped, no $(TXCG_SRC)")
# vu-open: V/UHF's locks out of the way, for the tests that look at what lies behind them; the locks themselves: test_vu_open and test_vu_ways
VU_IN = -DTXC_VU_70_CHIP_READY=1u -DPMR171_VU_FM_IF=1 -DPMR171_VU_SB_SOUND=1
# and the switch off, on the numbers of before anything was read, which those tests were written on: a number typed into vu_bench.h, or a step
# opened, is for test_vu_open_own and test_vu_ways_own, not for them
VU_WAS = -DPMR171_VU_OPEN=0 -DVU70_CHIP_REV_LINE=0.0f -DVU70_CHIP_LEAST_W=3.0f -DVU70_HZ_CHIP=432000000u -DVU2M_REV_LINE=0.0f -DVU2M_LEAST_W=2.0f \
    -DVU70_REV_LINE=0.0f -DVU70_LEAST_W=3.0f -DVU70_SETTLE=250u
build/test_txcarrier build/test_txcarrier_hold build/test_txc_glue build/test_vu2m build/test_vu70 build/test_vu70g build/test_vu70g2 \
    build/test_txrxswitch build/test_txrxswitch_dev build/test_txrxswitch_70 build/test_txrxswitch_on: CFLAGS += $(VU_IN) $(VU_WAS)
build/test_txswitch build/test_meters_glue: CFLAGS += $(VU_WAS)
# vu-2m-drive: the same file with 2 m's row ready, as it is only once the bench has read what is left
VU2M_ON = -DTXC_VU_2M_READY=1u
VU2M_T = $(if $(wildcard $(TXCG_SRC)),build/test_vu2m)
test: run-vu2m
.PHONY: run-vu2m
run-vu2m: $(VU2M_T) build/test_txswitch_2m
	$(if $(VU2M_T),timeout 300 ./build/test_vu2m,@echo "vu 2 m: skipped, no $(TXCG_SRC)")
	# vu-2m-next: 2 m's curve is undone once a block, after the last limit and before the factor
	test ! -f $(TXPK_TX) || awk '/^    TxProcessor_LimitPeak\(/{a=NR} /^    Pmr171TxCarrier_Curve\(/{b=NR;n++} /^    TxProcessor_IqFinalProcessing\(/{c=NR} END{exit !(a && a<b && b<c && n==1)}' $(TXPK_TX)
	./build/test_txswitch_2m
build/test_vu2m: build/test_txc_glue
	$(CC) $(CFLAGS) -Wno-unused-function -DVU2M_ON $(VU2M_ON) -Itest/txcglue_stub -I$(TXCG_INC) -Itxcarrier -DGLUE_SRC='"$(abspath build/txcg_src.c)"' -DRMTUNE='"$(abspath build/txcg_rmtune.c)"' test/test_txc_glue.c txcarrier/txcarrier.c txswitch/txswitch.c txrefuse/txrefuse.c $(BK) $(SIP) $(SPL) -o $@ -lm
# vu-70-side: 70 cm by the IF path, shut as it ships: the rule on a made-up radio with its rows ready; the glue with them ready, 2 m shut and
# not (test_txc_glue and test_vu2m have them shut); the mode table open
VU70_ON = -DTXC_VU_70_IF_READY=1u
test: run-vu70
.PHONY: run-vu70
run-vu70: build/test_vu70 build/test_txswitch_70 $(if $(TXRX_T),build/test_txrxswitch_70 build/test_txrxswitch_on) $(if $(wildcard $(TXCG_SRC)),build/test_vu70g build/test_vu70g2)
	./build/test_vu70
	./build/test_txswitch_70
	$(if $(TXRX_T),timeout 300 ./build/test_txrxswitch_70 && timeout 300 ./build/test_txrxswitch_on)
	$(if $(wildcard $(TXCG_SRC)),timeout 300 ./build/test_vu70g && timeout 300 ./build/test_vu70g2,@echo "vu 70 glue: skipped, no $(TXCG_SRC)")
build/test_vu70: test/test_vu70.c txcarrier/txcarrier.c txcarrier/txcarrier.h meters/meters.c meters/meters.h meters/vu_bench.h $(BK) $(SIP) | build
	$(CC) $(CFLAGS) $(VU70_ON) -Itxcarrier test/test_vu70.c txcarrier/txcarrier.c meters/meters.c $(BK) $(SIP) -o $@ -lm
build/test_vu70g build/test_vu70g2: build/test_txc_glue
	$(CC) $(CFLAGS) -Wno-unused-function -DVU70_ON $(VU70_ON) $(if $(filter %g2,$@),$(VU2M_ON) -UVU70_SETTLE -DVU70_SETTLE=400u) -Itest/txcglue_stub -I$(TXCG_INC) -Itxcarrier -DGLUE_SRC='"$(abspath build/txcg_src.c)"' -DRMTUNE='"$(abspath build/txcg_rmtune.c)"' test/test_txc_glue.c txcarrier/txcarrier.c txswitch/txswitch.c txrefuse/txrefuse.c $(BK) $(SIP) $(SPL) -o $@ -lm
# vu-70-mend: the switch glue's drive row by the sound, 70 cm's rows ready
build/test_txrxswitch_70: build/test_txrxswitch
	$(CC) $(CFLAGS) -DVU70_ON $(VU70_ON) -DSWITCH='"$(abspath build/txrxswitch_rm.c)"' -DGLUEH='"$(abspath build/txrxswitch_glue.h)"' -DGLUE='"$(abspath build/txrxswitch_glue.c)"' -Itxcarrier test/test_txrxswitch.c txcarrier/txcarrier.c $(BK) $(SIP) $(TXSW) $(EEC) softi2c/softi2c.c $(TXP) txrefuse/txrefuse.c -o $@ -lm
# vu-open: and with the confirm switch at 1, the 70 cm IF rows still shut: 57 under 432 MHz is then the row's own doing
build/test_txrxswitch_on: build/test_txrxswitch
	$(CC) $(CFLAGS) -DPMR171_VU_CONFIRM=3 -DSWITCH='"$(abspath build/txrxswitch_rm.c)"' -DGLUEH='"$(abspath build/txrxswitch_glue.h)"' -DGLUE='"$(abspath build/txrxswitch_glue.c)"' -Itxcarrier test/test_txrxswitch.c txcarrier/txcarrier.c $(BK) $(SIP) $(TXSW) $(EEC) softi2c/softi2c.c $(TXP) txrefuse/txrefuse.c -o $@ -lm
# vu-open: the one switch at each of its steps, on made-up bench numbers (test/vu_made.inc): what is refused, and key-ups through the drive
# rule, the meter and the protection; the switch glue wide open; the hold under the top; and, for each number the switch waits on
# (vu_open.h), a build with that one alone left as nobody has read it, which must stop and say its name
VU_MADE = -include test/vu_made.inc
VUO_SRC = test/test_vu_open.c txcarrier/txcarrier.c txswitch/txswitch.c txrefuse/txrefuse.c txprotect/txprotect.c $(TXP)
VUO_N = 0 1 2 3 4 5 6 7
VUO_T = $(VUO_N:%=build/test_vu_open%)
# and the switch as it stands in the file, on the file's own numbers alone
VUO_OWN = build/test_vu_open_own
# every way in (the keys, CAT and the FT-817, the links, TUNE, VOX, split and a shift, XIT, a keyed move) at each sum of the steps: test_spur's cut-outs
VUW_T = $(if $(wildcard $(TXCG_SRC)),$(VUO_N:%=build/test_vu_ways%) build/test_vu_ways_own)
test: run-vuopen
.PHONY: run-vuopen test_vu_waits
run-vuopen: $(VUO_T) $(VUO_OWN) $(VUW_T) build/test_txcarrier_hold $(if $(TXRX_T),build/test_txrxswitch_open) test_vu_waits
	@for t in $(VUO_T) $(VUO_OWN) $(VUW_T); do timeout 300 ./$$t || exit 1; done
	./build/test_txcarrier_hold
	$(if $(TXRX_T),timeout 300 ./build/test_txrxswitch_open)
$(VUO_T): build/test_vu_open%: $(VUO_SRC) $(MTR) $(BK) $(SIP) test/vu_made.inc meters/vu_bench.h meters/vu_open.h | build
	$(CC) $(CFLAGS) $(if $(filter 0,$*),,$(VU_MADE)) -DPMR171_VU_OPEN=$* -Itxcarrier $(sort $(filter %.c,$^)) -o $@ -lm
$(VUO_OWN): $(VUO_SRC) $(MTR) $(BK) $(SIP) meters/vu_bench.h meters/vu_open.h | build
	$(CC) $(CFLAGS) -Itxcarrier $(sort $(filter %.c,$^)) -o $@ -lm
$(VUW_T): build/test_vu_ways%: test/test_vu_ways.c test/test_spur.c build/test_spur test/vu_made.inc meters/vu_bench.h meters/vu_open.h $(MTR) $(SPL)
	$(CC) $(CFLAGS) -Wno-unused-function -DVU_WAYS $(if $(filter _own,$*),,$(if $(filter 0,$*),,$(VU_MADE)) -DPMR171_VU_OPEN=$*) -Itest/txcglue_stub -I$(TXCG_INC) -Itxcarrier -DGLUE_SRC='"$(abspath build/spur_glue.c)"' -DRMTUNE='"$(abspath build/spur_tune.c)"' -DREQS='"$(abspath build/spur_reqs.c)"' -DREQ='"$(abspath build/spur_req.c)"' -DHEAD='"$(abspath build/spur_head.c)"' test/test_vu_ways.c txcarrier/txcarrier.c txswitch/txswitch.c txrefuse/txrefuse.c $(MTR) $(TXP) $(BK) $(SIP) -o $@ -lm $(SPL)
# the tone burst's key, ui_driver.c's own text
BRST_SRC = ../uhsdr/mchf-eclipse/drivers/ui/ui_driver.c
test: $(if $(wildcard $(BRST_SRC)),run-burst)
.PHONY: run-burst
run-burst: build/test_burst
	./build/test_burst
build/test_burst: test/test_burst.c test/glue_cut.awk $(BRST_SRC) txrefuse/txrefuse.h | build
	awk -f test/glue_cut.awk -v re='^static void UiAction_ChangeRxFilterOrFmToneBurst[(]' $(BRST_SRC) > build/burst_src.c
	@grep -q 'tone_burst_active = 1' build/burst_src.c || { echo "burst: the key's text not found in $(BRST_SRC)"; exit 1; }
	$(CC) $(CFLAGS) -DBURST='"$(abspath build/burst_src.c)"' test/test_burst.c -o $@
build/test_txcarrier_hold: build/test_txcarrier
	$(CC) $(CFLAGS) -DVU70_HOLD=1u -Itxcarrier -Imeters txcarrier/txcarrier.c $(BK) $(SIP) $(EXP) $(EEC) $(MTR) test/test_txcarrier.c -o $@ -lm
build/test_txrxswitch_open: build/test_txrxswitch
	$(CC) $(CFLAGS) -DVU70_ON $(VU_MADE) $(VU_IN) -DPMR171_VU_OPEN=7 -DSWITCH='"$(abspath build/txrxswitch_rm.c)"' -DGLUEH='"$(abspath build/txrxswitch_glue.h)"' -DGLUE='"$(abspath build/txrxswitch_glue.c)"' -Itxcarrier test/test_txrxswitch.c txcarrier/txcarrier.c $(BK) $(SIP) $(TXSW) $(EEC) softi2c/softi2c.c $(TXP) txrefuse/txrefuse.c -o $@ -lm
test_vu_waits: | build
	@sh test/vu_waits.sh "$(CC) $(CFLAGS) -Itxcarrier" "$(VUO_SRC) $(MTR) $(BK) $(SIP)"
build/test_txswitch_70: $(TXSW) test/test_txswitch.c | build
	$(CC) $(CFLAGS) -DTXSW_VU_70_OPEN=0x3Fu $^ -o $@
build/test_txswitch_2m: $(TXSW) test/test_txswitch.c | build
	$(CC) $(CFLAGS) -DTXSW_VU_2M_OPEN=0x3Fu $^ -o $@
build/test_txc_glue: test/test_txc_glue.c $(wildcard test/txcglue_stub/*.h) $(TXCG_SRC) $(TXCG_INC)pmr171_pll_glue.c $(RM_SRC) txcarrier/txcarrier.c txswitch/txswitch.c $(BK) $(SIP) $(SPL) | build
	cp $(TXCG_SRC) build/txcg_src.c
	awk '/^bool RadioManagement_Tune\(bool tune\)$$/{p=1} p{print} p&&/^}/{exit}' $(RM_SRC) > build/txcg_rmtune.c
	@test "$$(grep -c 'RadioManagement_SwitchTxRx(TRX_MODE_TX,true)' build/txcg_rmtune.c)" = 1 || { echo "txc glue: RadioManagement_Tune not found in $(RM_SRC)"; exit 1; }
	awk '/^void Pmr171Pll_DelayUs\(/{p=1} p{print} p&&/^}/{exit}' $(TXCG_INC)pmr171_pll_glue.c | sed '1s/Pmr171Pll_DelayUs/pll_delay_us/' > build/txcg_delay.c
	@test "$$(grep -c 'pll_delay_us(uint32_t us)' build/txcg_delay.c)" = 1 || { echo "txc glue: Pmr171Pll_DelayUs not found"; exit 1; }
	$(CC) $(CFLAGS) -DDELAY_SRC='"$(abspath build/txcg_delay.c)"' -Itest/txcglue_stub -I$(TXCG_INC) -Itxcarrier -DGLUE_SRC='"$(abspath build/txcg_src.c)"' -DRMTUNE='"$(abspath build/txcg_rmtune.c)"' test/test_txc_glue.c txcarrier/txcarrier.c txswitch/txswitch.c txrefuse/txrefuse.c $(BK) $(SIP) -o $@ -lm $(SPL)

# spur-guard: no TX on 10 m or 6 m, in any mode: every request, split, XIT, the tune and the chain, over the
# whole tx-carrier glue; and nothing else in the fork switches to TX
SPUR_T = $(if $(wildcard $(TXCG_SRC)),build/test_spur)
test: run-spur
.PHONY: run-spur
run-spur: $(SPUR_T)
	$(if $(SPUR_T),timeout 300 ./build/test_spur,@echo "spur: skipped, no $(TXCG_SRC)")
build/test_spur: test/test_spur.c $(wildcard test/txcglue_stub/*.h) $(TXCG_SRC) $(RM_SRC) txcarrier/txcarrier.c txswitch/txswitch.c txrefuse/txrefuse.c $(TXP) $(BK) $(SIP) $(SPL) | build
	cp $(TXCG_SRC) build/spur_glue.c
	awk '/^bool RadioManagement_Tune\(bool tune\)$$/{p=1} p{print} p&&/^}/{exit}' $(RM_SRC) > build/spur_tune.c
	awk '/^(void|bool) RadioManagement_Request_TxOn[A-Za-z]*\(\)$$/{p=1} p{print} p&&/^}/{p=0}' $(RM_SRC) > build/spur_reqs.c
	@test "$$(grep -c '^\(void\|bool\) RadioManagement_Request_TxOn' build/spur_reqs.c)" = 6 || { echo "spur: not the six TX requests test_spur drives in $(RM_SRC)"; exit 1; }
	awk '/\/\/ we are asked to start TX/{p=1} p{print} p&&/^        }$$/{exit}' $(RM_SRC) > build/spur_req.c
	awk '/^void RadioManagement_SwitchTxRx\(/{f=1} f&&/^    if\(is_splitmode\(\)\)/{p=1} p&&/is_demod_psk\(\)/{exit} p{print}' $(RM_SRC) > build/spur_head.c
	@test "$$(grep -c 'Pmr171TxCarrier_SpurRefused(tune_new\|Pmr171TxRefuse_Note(why)\|Pmr171UiKeys_XitHz()' build/spur_head.c)" = 3 || { echo "spur: the key-up's text not found in $(RM_SRC)"; exit 1; }
	@grep -qF 'EEPROM_PMR171_SPUR_TX, &pmr171_spur_tx, 0, 0, 1}' $(dir $(RM_SRC))ui_configuration.c || { echo "spur: the store's row for 10 m and 6 m TX does not start off"; exit 1; }
	@test "$$(grep -rhE --include=*.c 'SwitchTxRx\(TRX_MODE_TX' $(dir $(RM_SRC)).. | wc -l)" = 2 || { echo "spur: a third caller switches to TX: test_spur drives the tune and the main loop's request only"; exit 1; }
	$(CC) $(CFLAGS) -Wno-unused-function -Itest/txcglue_stub -I$(TXCG_INC) -Itxcarrier -DGLUE_SRC='"$(abspath build/spur_glue.c)"' -DRMTUNE='"$(abspath build/spur_tune.c)"' -DREQS='"$(abspath build/spur_reqs.c)"' -DREQ='"$(abspath build/spur_req.c)"' -DHEAD='"$(abspath build/spur_head.c)"' test/test_spur.c txcarrier/txcarrier.c txswitch/txswitch.c txrefuse/txrefuse.c $(TXP) $(BK) $(SIP) -o $@ -lm $(SPL)

BKG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_bk4819_glue.c
BKG_T = $(if $(wildcard $(BKG_SRC)),build/test_bk_glue)
test: run-bkglue
.PHONY: run-bkglue
run-bkglue: $(BKG_T)
	$(if $(BKG_T),timeout 300 ./build/test_bk_glue,@echo "bk glue: skipped, no $(BKG_SRC)")
build/test_bk_glue: test/test_bk_glue.c $(wildcard test/bkglue_stub/*.h) $(BKG_SRC) $(BK) | build
	cp $(BKG_SRC) build/bkg_src.c
	$(CC) $(CFLAGS) -Itest/bkglue_stub -I$(dir $(BKG_SRC)) -Ibk4819 -DGLUE_SRC='"$(abspath build/bkg_src.c)"' test/test_bk_glue.c $(BK) -o $@

# CW, RTTY and PSK31 receive (decoders-own)
TEXTRX = decrx/cwrx.c decrx/rttyrx.c decrx/pskrx.c
test: run-textrx run-textglue
check: check-textrx
.PHONY: run-textrx run-textglue check-textrx
# UHSDR's PSK table, for the TX table's test (uhsdr/, gitignored): skipped when it isn't there
OLD_PSK ?= ../uhsdr/mchf-eclipse/drivers/audio/psk.c
RTTY_SEND := ../uhsdr/mchf-eclipse/drivers/audio/rtty.c
build/test_textrx: $(TEXTRX) decrx/textrx.h decrx/varicode.inc test/test_textrx.c $(RTTY_SEND) | build
	awk '/^static void Rtty_BaudotAdd\(/{p=1;n++} p{print} p&&/^}/{p=0} END{exit n!=1}' $(RTTY_SEND) > build/rtty_send_bits.c || { echo "textrx: Rtty_BaudotAdd not found in $(RTTY_SEND)"; exit 1; }
	$(CC) $(CFLAGS) -DRTTY_SEND_BITS='"$(abspath build/rtty_send_bits.c)"' -DOLD_PSK='"$(OLD_PSK)"' $(TEXTRX) test/test_textrx.c -o $@ -lm
TEXTGLUE := ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_textrx_glue.c
build/test_textglue: $(TEXTRX) $(TEXTGLUE) decrx/textrx.h decrx/varicode.inc $(wildcard test/textglue_stub/*.h) test/test_textglue.c | build
	$(CC) $(CFLAGS) -Itest/textglue_stub -Idecrx $(TEXTRX) $(TEXTGLUE) test/test_textglue.c -o $@ -lm
run-textglue: build/test_textglue
	timeout 300 ./build/test_textglue
run-textrx: build/test_textrx
	timeout 900 ./build/test_textrx
check-textrx:
	$(CC) $(CFLAGS) -fsyntax-only $(TEXTRX)
# arm-sin: the DSP library's fast sine and cosine, from the H7 image's own sources, against the computer's
UMCHF   = ../uhsdr/mchf-eclipse
H7DSP   = $(UMCHF)/basesw/ovi40-h7/Drivers/CMSIS
H7SIN   = $(addprefix $(H7DSP)/DSP/Source/,FastMathFunctions/arm_sin_f32.c FastMathFunctions/arm_cos_f32.c CommonTables/arm_common_tables.c)
H7SIN_O = $(patsubst %.c,build/h7sin/%.o,$(notdir $(H7SIN)))
test: run-armsin run-romtab
# flash-room: the tables the image builds at start against their plain sources, and the generated halves up to date
ROMT_D    = $(UMCHF)/drivers
ROMT_N    = $(ROMT_D)/pmr171/pmr171_romtab_names.h
ROMT_TAPS = $(shell awk '$$2 ~ /^IQ_RX_NUM_TAPS(_HI|_LO)?$$/ && !/\/\// { printf "-D%s=%s ", $$2, $$3 }' $(ROMT_D)/audio/filters/filters.h)
.PHONY: run-romtab
run-romtab: build/test_romtab
	./build/test_romtab
	./build/test_romtab --emit | cmp - $(ROMT_D)/pmr171/pmr171_romtab_data.h
build/romtab_plain.c: $(ROMT_D)/audio/filters/iq_rx_filter.c $(ROMT_D)/audio/filters/iq_rx_filter_am.c $(ROMT_D)/audio/audio_nr.c $(ROMT_D)/ui/lcd/ui_spectrum.c $(ROMT_N) $(ROMT_D)/pmr171/pmr171_romtab.h | build
	{ echo "#include \"$(abspath $(ROMT_N))\""; echo "#include \"$(abspath $(filter %/arm_common_tables.c,$(H7SIN)))\""; echo "#define UHSDR_SPEC_ROM"; echo "#define _filters_h_"; \
	  echo "#include \"$(abspath $(ROMT_D)/audio/filters/iq_rx_filter.c)\""; echo "#include \"$(abspath $(ROMT_D)/audio/filters/iq_rx_filter_am.c)\""; \
	  awk '/const float32_t (SQRT_von_Hann_256|von_Hann_512 |von_Hann_1024 )/ && !/\/\/|extern/ { sub(/_256\[/, "_256_plain["); sub(/Hann_512 /, "Hann_512_plain "); sub(/Hann_1024 /, "Hann_1024_plain "); p = 1 } p { print } p && /};/ { p = 0 }' \
	    $(ROMT_D)/audio/audio_nr.c $(ROMT_D)/ui/lcd/ui_spectrum.c; \
	  echo "#include \"$(abspath $(ROMT_D)/pmr171/pmr171_romtab.h)\""; \
	  echo "#define Y(name) const unsigned name##_n = sizeof name / 4;"; echo "#define X(name, n) Y(name)"; \
	  echo "#define SQRT_von_Hann_256 SQRT_von_Hann_256_plain"; echo "#define von_Hann_512 von_Hann_512_plain"; echo "#define von_Hann_1024 von_Hann_1024_plain"; \
	  echo "ROMTAB_ALL(X)"; } > $@
build/test_romtab: test/test_romtab.c build/romtab_plain.c $(ROMT_D)/pmr171/pmr171_romtab.c $(wildcard $(ROMT_D)/pmr171/pmr171_romtab*.h) $(filter %/arm_common_tables.c,$(H7SIN))
	$(CC) -std=gnu11 -O1 -w -Wno-implicit-function-declaration $(ROMT_TAPS) -DARM_MATH_CM7 -D__FPU_PRESENT=1U -I$(H7DSP)/DSP/Include -I$(H7DSP)/Include -c build/romtab_plain.c -o build/romtab_plain.o
	$(CC) $(CFLAGS) -I$(ROMT_D)/pmr171 test/test_romtab.c $(ROMT_D)/pmr171/pmr171_romtab.c build/romtab_plain.o -o $@
.PHONY: run-armsin
run-armsin: build/test_armsin
	timeout 300 ./build/test_armsin
$(H7SIN_O): build/h7sin/%.o: $(H7SIN) | build
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 -O2 -w -Wno-implicit-function-declaration -DARM_MATH_CM7 -D__FPU_PRESENT=1U -I$(H7DSP)/DSP/Include -I$(H7DSP)/Include -c $(filter %/$*.c,$(H7SIN)) -o $@
build/test_armsin: test/test_armsin.c $(H7SIN_O)
	$(CC) $(CFLAGS) -D_GNU_SOURCE $^ -o $@ -lm

# ft2: FT2 on ft8_lib (firmware/ft2, docs/reports/ft2-core.md). POTACAT's FT2
# (third_party/ft2, GPL-3.0-or-later) is built only as the host tests' reference.
FT2      = ft2/ft2.c
FT2_REF  = $(addprefix third_party/ft2/,ft2_encode.c ft2_decode.c ft2_sync.c)
FT2_REFO = $(patsubst third_party/ft2/%.c,build/ft2ref/%.o,$(FT2_REF))
test: run-ft2
.PHONY: run-ft2 ft2-table ft2-size
run-ft2: build/test_ft2
	timeout 900 ./build/test_ft2
ft2-table: build/test_ft2
	timeout 1800 ./build/test_ft2 --table
build/ft2ref/%.o: third_party/ft2/%.c third_party/ft2/ft2_constants.h | build
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 -O2 -Ithird_party -Ithird_party/ft2 -c $< -o $@
build/test_ft2: $(ARN) $(FX) $(FT2) ft2/ft2.h test/test_ft2.c $(FTL_OBJ) $(FX_H) $(FT2_REFO) | build
	$(CC) $(CFLAGS) -Ift2 $(filter %.c %.o,$^) -o $@ -lm
# ours on the M7 at -Os, and its deepest stacks (ft8-size has ft8_lib's and fx's)
ft2-size: | build
	@mkdir -p build/m7
	$(M7) -std=c11 -Wall -Wextra -Werror -Iarena -Ift8 -Ift2 -I$(FTL_DIR) -c $(FT2) -o build/m7/ft2.o
	arm-none-eabi-size build/m7/ft2.o | tail -1
	@sort -k2 -n -r build/m7/ft2.su | head -3

# sideband-free round 6: the real Pmr171ModeKey_Set with the real dial table, and the channel list's set_mode
CHUIG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_chanui_glue.c
# round 7: and UHSDR's own ways into DIGI, real: the DIGI enable and the MODE key's next mode (radio_management.c),
# the A/B swap, a band change and the digital mode box (ui_driver.c)
UID_SRC ?= ../uhsdr/mchf-eclipse/drivers/ui/ui_driver.c
# sb-digi: band_to's modes after the band memory (pmr171_uikeys_glue.c)
UKG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uikeys_glue.c
build/test_modeset_glue: test/test_modeset_glue.c $(OPG_SRC) $(MKG_SRC) $(CHUIG_SRC) $(RM_SRC) $(UID_SRC) $(UKG_SRC) $(CATG_SRC) $(CATDRV_SRC) $(UIM) $(UIK) $(CORE) | build
	awk '/^static uint32_t (b_told|cat_kept)/ || /^(static )?(void|int|bool|uint8_t) (glue_set_(freq|mode|band)|glue_select_vfo|cat_kept_now|cw_told_pass|mode_to_cat|Pmr171Cat_(CwTold|CwCode|Mode(Now|Demod|Taken|Apply)))\(/ || /^static uint8_t cw_told/{p=1} p{print} p&&(/^}/||/^static uint(32|8)_t (b_told|cat_kept|cw_told)/){p=0}' $(CATG_SRC) > build/mset_cat.c
	awk '/^static uint8_t mode_out\(/{p=1} p{print} p&&/^}/{p=0}' $(OPG_SRC) >> build/mset_cat.c
	grep -E '^    (const uint8_t  act_m =|s[.]mode_[ab] = on_b|cat_kept_m.0. = s)' $(CATG_SRC) > build/mset_cwf.c
	@test "$$(awk '/^void CatDriver_HandleProtocol/{p=1} p{print} p&&/^}/{exit}' $(CATG_SRC) | grep -c 'cw_told_pass();')" = 1 || { echo "modeset glue: the main loop doesn't look whether CW is still on"; exit 1; }
	awk '/case FT817_(SET_FREQ|MODE_SET|TOGGLE_VFO):/{p=1} /case FT817_(GET_FREQ|PTT_ON|SPLIT_ON):/{p=0} p{print}' $(CATDRV_SRC) > build/mset_ft.c
	awk '/case 0x55:/{p=1} p{print} p&&/^        }$$/{exit}' $(CATDRV_SRC) > build/mset_ftee.c
	awk '/case FT817_GET_FREQ:/{g=1} g&&/switch\(ts.dmod_mode\)/{p=1} p{print} p&&/bc = 5;/{exit}' $(CATDRV_SRC) > build/mset_ftrd.c
	awk '/^static bool mode_kept;/{print} /^(static void band_modes|static void band_go|static void band_to|void Pmr171UiKeys_Tune(Dial|Band(Keep)?))\(.*\)$$/{p=1} p{print} p&&/^}/{p=0}' $(UKG_SRC) > build/mset_ukg.c
	awk '/^static void (set_mode|set_mode_sides|set_cat_mode)\(.*\)$$/{p=1} p{print} p&&/^}/{p=0}' $(CHUIG_SRC) > build/chuig_fn.c
	awk '/^(uint32_t RadioManagement_SSB_AutoSideBand|bool RadioManagement_(IsApplicableDemodMode|ModeNeedsTranslation)|uint32_t RadioManagement_NextNormalDemodMode|void RadioManagement_ToggleVfoAB|uint32_t RadioManagement_NextAlternativeDemodMode)\(.*\)( [{])?$$/{p=1} p{print} p&&/^}/{p=0}' $(RM_SRC) > build/mset_rm.c
	awk '/^(static (int sb_now|int sb_at|void sb_hand|int mk_set|void sb_start|uint8_t sb_set|void note|unsigned heard)|static void fdv_gone|void Pmr171ModeKey_SbLoad|int Pmr171ModeKey_(Set|Back)|void Pmr171ModeKey_(Hand|Prog(Side|Other)?)|static unsigned heard_on|void Pmr171ModeKey_NotPick|unsigned Pmr171ModeKey_Now|int Pmr171ModeKey_CwLsb|void Pmr171ModeKey_DigiStart|void Pmr171ModeKey_DigiFlip|void Pmr171ModeKey_DecSide|static uint16_t voice_side|void Pmr171ModeKey_(Poll|OwnSave|OwnBack)|uint16_t Pmr171ModeKey_(Band|Swap)Demod|uint16_t Pmr171ModeKey_SideAt|uint32_t Pmr171ModeKey_SsbSide|uint16_t Pmr171ModeKey_BandSide|uint16_t Pmr171ModeKey_BandNew)\(.*\)$$/{p=1} p{print} p&&/^}/{p=0}' $(MKG_SRC) > build/mset_fn.c
	awk '/^(static void UiDriver_ToggleDigitalMode|static void UiDriver_ChangeToNextDemodMode|void UiDriver_SelectBandMemory|void UiAction_ChangeDigitalMode)\(.*\)$$/{p=1} p{print} p&&/^}/{p=0}' $(UID_SRC) > build/mset_uid.c
	awk '/^(static uint8_t mode_now|const char \*Pmr171UiModes_Side)\(void\)$$/{p=1} p{print} p&&/^}/{p=0}' $(dir $(MKG_SRC))pmr171_uimodes_glue.c > build/mset_umg.c
	awk '/^static (ua_ft8_t ft8t;|uint8_t last_text)/{print} /^static (bool (ft8|text)_open|void ft8_back)\(.*\)$$/{p=1} p{print} p&&/^}/{p=0}' $(dir $(MKG_SRC))pmr171_uiapps_glue.c > build/mset_tile.c
	$(CC) $(CFLAGS) -DTILE_FN='"$(abspath build/mset_tile.c)"' -DCWF_FN='"$(abspath build/mset_cwf.c)"' -DFTRD_FN='"$(abspath build/mset_ftrd.c)"' -DUMG_FN='"$(abspath build/mset_umg.c)"' -DMKG_FN='"$(abspath build/mset_fn.c)"' -DCHUIG_FN='"$(abspath build/chuig_fn.c)"' -DRM_FN='"$(abspath build/mset_rm.c)"' -DUID_FN='"$(abspath build/mset_uid.c)"' -DUKG_FN='"$(abspath build/mset_ukg.c)"' -DCAT_FN='"$(abspath build/mset_cat.c)"' -DFT_FN='"$(abspath build/mset_ft.c)"' -DFTEE_FN='"$(abspath build/mset_ftee.c)"' test/test_modeset_glue.c $(UIM) $(UIK) $(UIA) $(KEY) rxpanel/rxpanel.c rxpanel/cwpanel.c $(CORE) -o $@
build/test_chanui_keyed: test/test_chanui_keyed.c $(CKG_SRC) $(CATG_SRC) $(dir $(CATG_SRC))pmr171_menu_glue.c $(dir $(CATG_SRC))pmr171_txprotect_glue.c $(dir $(CATG_SRC))../cat/cat_driver.c $(UID_SRC) $(UID_SRC:ui_driver.c=ui_configuration.c) $(UID_SRC:ui/ui_driver.c=pmr171/pmr171_uikeys_glue.c) $(UID_SRC:ui/ui_driver.c=pmr171/pmr171_swrsweep_glue.c) $(RM_SRC) $(CUI) $(WCN) $(MMP) channel/channel_manager.c $(OPR) $(SCN) $(TXP) worldchan/worldchan.h | build
	awk '/\/\/ we are asked to start TX/{p=1} p{print} p&&/^        }$$/{exit}' $(RM_SRC) > build/ckg_req.c
	awk '/^bool RadioManagement_ModeNeedsTranslation\(/{p=1} p{print} p&&/^}/{exit}' $(RM_SRC) > build/ckg_rm.c
	@test "$$(grep -c Pmr171ChanUi_KeyUpWait build/ckg_req.c)" = 1 || { echo "chanui keyed: the PTT request's text not found in $(RM_SRC)"; exit 1; }
	awk '/^#define (QN|LIST_W|SAY_MS|TYPED_MS) / ||(/^static [^(]*;/ && !/ line_(own|cur)/) || /^enum want_how / || /^static void recall_body\(uint16_t idx\);/' $(CKG_SRC) > build/ckg_decl.c
	awk '/^(static void (lv_follow|recall|recall_body|chan_filter|read_vfo|save_vfo|restore_vfo|scan_vfo|vfo_snap|own_mode|want_put|list_vfo|apply_named|act|list_hide|scan_retune|scan_tick|cat_mode_act|rem_apply|remote_apply|remote_end|wc_start)|void Pmr171ChanUi_(KeyEvent|Turn|CatMode|Tick|FreqMoved|RemoteApply|RemoteWill|RemoteB|MoveTaken|ChanTouched|PowerOff|BandSlot)|static int (ab_on_channel|ab_busy)|static void ab_now|int Pmr171ChanUi_(KeyUpWait|Waiting|Applied|SaveOwn|SwapAB|CopyAB|AbBusy|RemoteSet|SplitSet|LinkScan)|void Pmr171ChanUi_ScanInfo)\(/{p=1} p{print} p&&(/^}/||/^[a-z].*\{.*\}$$/||/^static [^=]*\);$$/){p=0}' $(CKG_SRC) > build/ckg_fn.c
	@L="$$(grep -rlE --include='*.[ch]' --exclude-dir=test --exclude-dir=build 'chanui\.h"|struct chanui|chanui_set_on' . ../uhsdr | grep -vE '(^|/)chanui/chanui\.[ch]$$' | xargs -r grep -HnE 'chanui_set_on\(|[.>]on[[:space:]]*([-+*/|&^]|<<|>>)?=([^=]|$$)')"; \
	test "$$(printf '%s\n' "$$L" | grep -c .)" = 1 && printf '%s\n' "$$L" | grep -q 'pmr171_chanui_glue\.c:[0-9]*: *chanui_set_on(&cui, ' \
	  && test "$$(awk '/^static void apply_named\(void\)$$/{p=1} p{print} p&&/^}/{exit}' $(CKG_SRC) | grep -c 'chanui_set_on(')" = 1 \
	  || { echo "chanui keyed: the channel in use is written besides apply_named's chanui_set_on: $$L"; exit 1; }
	$(CC) $(CFLAGS) -c -Dscan_step=scan_step_real $(SCN) -o build/ckg_scan.o
	awk '/^static bool scan_mem\(/{print} /^static void scan_own_save\(|^static bool scan_begin\(/{p=1} p{print} p&&/^}/{p=0}' $(CKG_SRC) | sed 's/^static bool scan_begin(/static bool scan_begin_real(/' > build/ckg_begin.c   # world-scan
	@test "$$(grep -c . build/ckg_begin.c)" -gt 30 || { echo "chanui keyed: the scan's start not found in $(CKG_SRC)"; exit 1; }
	awk '/^static int (glue_chan_write|glue_vfo_ab_busy)\(/{p=1} p{print} p&&/^}/{p=0}' $(CATG_SRC) > build/ckg_cat.c
	awk '/^static uint32_t (b_told|cat_kept)/ || /^static (void (sandbox_note|glue_set_(freq|mode|band|split)|cat_(set_split|power))|uint32_t tell_b|bool cat_kept_now)\(/{p=1} p{print} p&&(/^}/||/^static uint32_t (b_told|cat_kept)/){p=0}' $(CATG_SRC) > build/ckg_catset.c
	awk '/case FT817_SPLIT_ON:/{p=1} /case FT817_PTT_OFF:/{exit} p{print}' $(dir $(CATG_SRC))../cat/cat_driver.c > build/ckg_ftsplit.c
	awk '/^static int row_change\(/{p=1} p{print} p&&/^}/{p=0}' $(dir $(CATG_SRC))pmr171_menu_glue.c > build/ckg_row.c
	awk '/^(void Pmr171TxProtect_RestoreNow|int Pmr171TxProtect_LevelTakes)\(/{p=1} p{print} p&&/^}/{p=0}' $(dir $(CATG_SRC))pmr171_txprotect_glue.c > build/ckg_restore.c
	awk '/ckg-save begin/{p=1} p{print} /ckg-save end/{exit}' $(UID_SRC:ui_driver.c=ui_configuration.c) > build/ckg_save.c
	awk '/^static uint16_t UiConfiguration_WriteOwn\(/{p=1} p{print} p&&/^}/{exit}' $(UID_SRC:ui_driver.c=ui_configuration.c) > build/ckg_wown.c
	$(CC) $(CFLAGS) -DCKG_BEGIN='"$(abspath build/ckg_begin.c)"' -DCKG_SAVEC='"$(abspath build/ckg_save.c)"' -DCKG_WOWN='"$(abspath build/ckg_wown.c)"' -DCKG_BANDSLOT=$$(cat $(UID_SRC) $(UID_SRC:ui/ui_driver.c=pmr171/pmr171_uikeys_glue.c) | grep -c 'Pmr171ChanUi_BandSlot(&own_hz') -DCKG_SWEEP_SCAN=$$(grep -c 'if (Pmr171ChanUi_Scanning()) return' $(UID_SRC:ui/ui_driver.c=pmr171/pmr171_swrsweep_glue.c)) -DCKG_RM='"$(abspath build/ckg_rm.c)"' -DCKG_DECL='"$(abspath build/ckg_decl.c)"' -DCKG_FN='"$(abspath build/ckg_fn.c)"' -DCKG_REQ='"$(abspath build/ckg_req.c)"' -DCKG_CAT='"$(abspath build/ckg_cat.c)"' -DCKG_CATSET='"$(abspath build/ckg_catset.c)"' -DCKG_ROW='"$(abspath build/ckg_row.c)"' -DCKG_RESTORE='"$(abspath build/ckg_restore.c)"' -DCKG_FTSPLIT='"$(abspath build/ckg_ftsplit.c)"' -DCKG_AUTOSAVE_NAMED=$$(grep -c 'Pmr171ChanUi_Named()' $(UID_SRC)) $$(grep -q '^int Pmr171ChanUi_SaveOwn' $(CKG_SRC) && echo -DCKG_SAVE) $$(grep -q '^void Pmr171ChanUi_MoveTaken' $(CKG_SRC) && echo -DCKG_MOVE_TAKEN) -DCKG_SAVE_OWN=$$(grep -c 'Pmr171ChanUi_SaveOwn(' $(UID_SRC:ui_driver.c=ui_configuration.c)) -DCKG_SWAP_HOOK=$$(grep -c 'if (Pmr171ChanUi_SwapAB())' $(UID_SRC)) -DCKG_COPY_HOOK=$$(grep -c 'if (Pmr171ChanUi_CopyAB())' $(UID_SRC)) -DCKG_CLEAR_AFTER=$$(awk '/save_own_in = false/{n++; if (!f) b=1} /retval = UiWriteSettingEEPROM_Filter\(\)/{f=1} END{print (n == 1 && !b) ? 1 : 0}' $(UID_SRC:ui_driver.c=ui_configuration.c)) test/test_chanui_keyed.c build/ckg_scan.o $(CUI) $(WCN) $(MMP) channel/channel_manager.c $(OPR) $(TXP) -o $@

# small-fixes-1: the S-meter's table search, cut from ui_driver.c, against a guard page past the table
SMT_T = $(if $(wildcard $(UID_SRC)),build/test_smeter_loop)
test: run-smeterloop
.PHONY: run-smeterloop
run-smeterloop: $(SMT_T)
	$(if $(SMT_T),timeout 300 ./build/test_smeter_loop,@echo "smeter loop: skipped, no $(UID_SRC)")
build/test_smeter_loop: test/test_smeter_loop.c $(UID_SRC) | build
	awk '/^#define[ \t]+S_Meter_Cal_Size/{print} /^const float S_Meter_Cal_dbm\[/{p=1} p{print} p&&/^};/{p=0}' $(UID_SRC) > build/smeter_tab.c
	awk '/\/\/ find corresponding signal level/{p=1} p{print} p&&/nothing to do here/{q=1} q&&/^[ \t]*}[ \t]*$$/{exit}' $(UID_SRC) > build/smeter_loop.c
	$(CC) $(CFLAGS) -DSMT_TAB='"$(abspath build/smeter_tab.c)"' -DSMT_LOOP='"$(abspath build/smeter_loop.c)"' test/test_smeter_loop.c -o $@

# usb-keyed: the main loop's call to the USB-A port's host, cut from ui_driver.c, over ST's own host core
USBHK_LIB = $(UID_SRC:drivers/ui/ui_driver.c=basesw/ovi40-h7/Middlewares/ST/STM32_USB_Host_Library/Core)
USBHK_CONF = $(UID_SRC:drivers/ui/ui_driver.c=basesw/ovi40-h7/Inc/usbh_conf.h)
USBHK_SRC = $(addprefix $(USBHK_LIB)/Src/,usbh_core.c usbh_ctlreq.c usbh_ioreq.c usbh_pipes.c)
USBHK_T = $(if $(wildcard $(UID_SRC)),build/test_usbhost_keyed)
test: run-usbhostkeyed
.PHONY: run-usbhostkeyed
run-usbhostkeyed: $(USBHK_T)
	$(if $(USBHK_T),timeout 300 ./build/test_usbhost_keyed,@echo "usb host keyed: skipped, no $(UID_SRC)")
build/test_usbhost_keyed: test/test_usbhost_keyed.c $(UID_SRC) $(USBHK_SRC) $(USBHK_CONF) | build
	@mkdir -p build/usbhk
	sed -e '/#include "stm32h7xx/d' -e '1i #include <stdint.h>' $(USBHK_CONF) > build/usbhk/usbh_conf.h
	awk '/^static void UiDriver_UsbHost[(]void[)]$$/{p=1} p{print} p&&/^}/{exit}' $(UID_SRC) > build/usbhk/call.c
	@grep -q 'MX_USB_HOST_Process()' build/usbhk/call.c || { echo "usb host keyed: UiDriver_UsbHost not found in ui_driver.c"; exit 1; }
	@test "$$(grep -c 'MX_USB_HOST_Process();' $(UID_SRC))" = 1 || { echo "usb host keyed: another call to the host in ui_driver.c"; exit 1; }
	$(CC) $(CFLAGS) -DPMR171_BOARD -D__IO=volatile -Wno-unused-parameter -Wno-sign-compare -Wno-implicit-fallthrough -Ibuild/usbhk -isystem $(USBHK_LIB)/Inc -DUSBHK_C='"$(abspath build/usbhk/call.c)"' test/test_usbhost_keyed.c $(USBHK_SRC) -o $@

# usb-a-wait: the same call over the host core and the keyboard class, with made-up devices and a made-up clock, and the
# HAL's port interrupt, start and stop and usbh_conf.c's part of the port over made-up registers, under the address sanitizer. The calls that wait (USBH_Delay, HAL_Delay, HAL_HCD_ResetPort) stay out of a pass
USBHW_HID = $(UID_SRC:drivers/ui/ui_driver.c=drivers/usb/host/class/HID)
USBHW_SRC = $(addprefix $(USBHW_HID)/Src/,usbh_hid.c usbh_hid_keybd.c usbh_hid_mouse.c usbh_hid_parser.c)
USBHW_GLUE = $(UID_SRC:drivers/ui/ui_driver.c=basesw/ovi40-h7/Src/usbh_conf.c)
USBHW_LL = $(UID_SRC:drivers/ui/ui_driver.c=basesw/ovi40-h7/Drivers/STM32H7xx_HAL_Driver/Src/stm32h7xx_ll_usb.c)
USBHW_HCD = $(USBHW_LL:stm32h7xx_ll_usb.c=stm32h7xx_hal_hcd.c)
USBHW_BITS = $(UID_SRC:drivers/ui/ui_driver.c=basesw/ovi40-h7/Drivers/CMSIS/Device/ST/STM32H7xx/Include/stm32h743xx.h)
USBHW_T = $(if $(wildcard $(UID_SRC)),build/test_usbhost_wait)
test: run-usbhostwait
# Built with the address sanitizer, so it can't start under ulimit -v either (see run-fxdec-san).
.PHONY: run-usbhostwait run-usbhostwait-san
run-usbhostwait: $(USBHW_T)
	@if [ "$$(ulimit -v)" = unlimited ]; then $(MAKE) -s run-usbhostwait-san; \
	else echo "usb host wait: not run under an address-space limit; make run-usbhostwait-san runs it"; fi
run-usbhostwait-san: $(USBHW_T)
	$(if $(USBHW_T),timeout 300 ./build/test_usbhost_wait,@echo "usb host wait: skipped, no $(UID_SRC)")
build/test_usbhost_wait: test/test_usbhost_wait.c build/test_usbhost_keyed $(USBHK_SRC) $(USBHW_SRC) $(USBHW_GLUE) $(USBHW_LL) $(USBHW_HCD) $(USBHW_BITS) | build
	grep -E '^#define +USB_OTG_(HPRT|GINTSTS|GINTMSK|GRSTCTL|GRXSTSP|HCCHAR|HCTSIZ|HCINTMSK|HCFG)_' $(USBHW_BITS) > build/usbhk/bits.h
	awk '/^(void HAL_HCD_(SOF|Connect|Disconnect)_Callback|(static )?(void|uint8_t|uint32_t|USBH_StatusTypeDef) USBH_LL_(PortReset|PortBits|PortHasDevice|PortIsOn|PortClock|ResetPortStart|ResetPortEnd))[(]/{p=1} p{print} p&&/^}/{p=0}' $(USBHW_GLUE) > build/usbhk/port1.c
	awk '!/;[ \t]*$$/&&/^(static void USB_StopFlush|HAL_StatusTypeDef USB_(StopHost|HC_StartXfer|InitFSLSPClkSel))[(]/{p=1} p{print} p&&/^}/{p=0}' $(USBHW_LL) > build/usbhk/port2.c
	awk '!/;[ \t]*$$/&&/^(void HAL_HCD_IRQHandler|static void HCD_(Port_IRQHandler|RXQLVL_IRQHandler|ReadPacket))[ (]/{p=1} p{print} p&&/^}/{p=0}' $(USBHW_HCD) > build/usbhk/port3.c
	@test "$$(cat build/usbhk/port[123].c | grep -c '^}')" = 18 || { echo "usb host wait: a part of the port's code isn't found"; exit 1; }
	sed -e 's/^\(void HAL_HCD\|HAL_StatusTypeDef USB\)/static &/' -e 's/USBx_HPRT0 *= /*hprt_w() = /' -e 's/USBx_HPRT0 *&= /*hprt_w() = USBx_HPRT0 \& /' build/usbhk/port2.c build/usbhk/port1.c build/usbhk/port3.c > build/usbhk/port.c
	@test "$$(cat $(USBHK_SRC) $(USBHW_SRC) | grep -cE '(USBH|HAL)_Delay *[(]')" = 1 || { echo "usb host wait: a wait besides USBH_ReEnumerate's, which nothing calls"; exit 1; }
	@! grep -q 'HAL_HCD_ResetPort' $(USBHW_GLUE) || { echo "usb host wait: the HAL's port reset waits 100 ms"; exit 1; }
	$(CC) $(CFLAGS) -DPMR171_BOARD -D__IO=volatile -Wno-unused-parameter -Wno-sign-compare -Wno-implicit-fallthrough -Wno-unused-but-set-variable -Ibuild/usbhk -isystem $(USBHK_LIB)/Inc -isystem $(USBHW_HID)/Inc -DUSBHK_C='"$(abspath build/usbhk/call.c)"' -g -fsanitize=address -DUSBPORT_C='"$(abspath build/usbhk/port.c)"' -DUSBBITS_H='"$(abspath build/usbhk/bits.h)"' test/test_usbhost_wait.c $(USBHK_SRC) $(USBHW_SRC) -o $@

# small-fixes-1: Pmr171Nor_Snapshot's CFG1 put back, cut from the NOR glue, on a stubbed SPI2
NORG_SRC ?= ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_nor_glue.c
NORSNAP_T = $(if $(wildcard $(NORG_SRC)),build/test_nor_snap)
test: run-norsnap
.PHONY: run-norsnap
run-norsnap: $(NORSNAP_T)
	$(if $(NORSNAP_T),timeout 300 ./build/test_nor_snap,@echo "nor snapshot: skipped, no $(NORG_SRC)")
build/test_nor_snap: test/test_nor_snap.c $(NORG_SRC) | build
	awk '/^#define NOR_MBR_/{print} /^static void Pmr171Nor_(Cfg1|Snapshot)\(/{p=1} p{print} p&&/^}/{p=0}' $(NORG_SRC) > build/norsnap_fn.c
	$(CC) $(CFLAGS) -DNORSNAP_FN='"$(abspath build/norsnap_fn.c)"' test/test_nor_snap.c -o $@
build/test_modekey_glue: test/test_modekey_glue.c $(MKG_SRC) $(CATG_SRC) $(DECG_SRC) $(OPG_SRC) sbflip/sbflip.c $(UIK) $(KEY) $(TXP) $(BRD) $(CORE) | build
	awk '/^(static (int sb_now|int sb_at|void sb_hand|void fdv_gone|void sb_start|uint8_t sb_set|void note|unsigned heard)|int Pmr171ModeKey_CwLsb|void Pmr171ModeKey_CwStart|unsigned Pmr171ModeKey_Now|void Pmr171ModeKey_(Hand|Prog(Side)?)|void Pmr171ModeKey_DigiStart|void Pmr171ModeKey_SbLoad|uint16_t Pmr171ModeKey_SideAt)\(.*\)$$/{p=1} p{print} p&&/^}/{p=0}' $(MKG_SRC) > build/mkg_fn.c
	awk '/^(void Pmr171Cat_ModeNow|uint8_t Pmr171Cat_ModeDemod|int Pmr171Cat_ModeApply)\(.*\)$$/{p=1} p{print} p&&/^}/{p=0}' $(CATG_SRC) > build/catg_fn.c
	awk '/^static bool (ssb_now|dec_mirror)\(/; /^static bool dec_flip\(/{p=1} p{print} p&&/^}/{p=0}' $(DECG_SRC) > build/decg_fn.c
	awk '/^static uint8_t mode_out\(/{p=1} p{print} p&&/^}/{p=0}' $(OPG_SRC) > build/opg_fn.c
	$(CC) $(CFLAGS) -DMKG_FN='"$(abspath build/mkg_fn.c)"' -DCATG_FN='"$(abspath build/catg_fn.c)"' -DDECG_FN='"$(abspath build/decg_fn.c)"' -DOPG_FN='"$(abspath build/opg_fn.c)"' test/test_modekey_glue.c sbflip/sbflip.c $(UIK) $(KEY) $(TXP) $(BRD) $(CORE) rxpanel/rxpanel.c rxpanel/cwpanel.c -o $@ -lm

# band-drive: keyed, a band redrawn (UiDriver_DisplayBandForFreq, ui_driver.c) or a power call that doesn't raise
# the level never raises the drive factor (RadioManagement_SetPowerLevel, radio_management.c), cut out and run over stubs
BDRV_T = $(if $(and $(wildcard $(RM_SRC)),$(wildcard $(UID_SRC))),build/test_banddrive)
test: run-banddrive
run-banddrive: $(BDRV_T)
	$(if $(BDRV_T),timeout 300 ./build/test_banddrive,@echo "banddrive: skipped, no $(RM_SRC) or $(UID_SRC)")
build/test_banddrive: test/test_banddrive.c $(RM_SRC) $(UID_SRC) $(EEC) softi2c/softi2c.c $(ATU) tuner/tuner.h $(TXP) | build
	awk '/^(static bool RadioManagement_SetBandPowerFactor|bool RadioManagement_SetPowerLevel|bool RadioManagement_SetPowerStep|uint8_t RadioManagement_PowerStep(Top(In)?|Use|Drive))\(/{p=1} p{print} p&&/^}/{p=0}' $(RM_SRC) \
		| sed -E 's|(ts\.tx_power_factor[[:space:]]*[-+*/]?=[^=][^;]*);|(\1, pf_wrote());|g' > build/bdrv_rm.c   # band-drive-2: each write seen
	awk '/^void (UiDriver_HandlePowerLevelChange|UiDriver_DisplayBandForFreq|UiAction_ChangePowerLevel)\(/{p=1} p{print} p&&/^}/{p=0}' $(UID_SRC) > build/bdrv_uid.c
	$(CC) $(CFLAGS) -Ituner -DPMR171_BOARD -DRM_FN='"$(abspath build/bdrv_rm.c)"' -DUID_FN='"$(abspath build/bdrv_uid.c)"' test/test_banddrive.c $(EEC) softi2c/softi2c.c $(ATU) $(TXP) -o $@ -lm

# review-next-image L1: what a note covered, drawn again
NOTER_SRC = ../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c
test: run-note-redraw
.PHONY: run-note-redraw
run-note-redraw: build/test_note_redraw
	./build/test_note_redraw
build/test_note_redraw: test/test_note_redraw.c test/glue_cut.awk $(NOTER_SRC) | build
	awk -f test/glue_cut.awk -v re='^void Pmr171UiApps_Redraw[(]' $(NOTER_SRC) > build/note_redraw.c
	$(CC) $(CFLAGS) -DREDRAW='"$(abspath build/note_redraw.c)"' test/test_note_redraw.c -o $@

# worldchan: the world's channel lists, made by tools/worldchan/gen.py, and their reader; its own lines
WCH = worldchan/wc_table.c
test: run-worldchan
check: check-worldchan
.PHONY: run-worldchan check-worldchan
run-worldchan: build/test_worldchan
	./build/test_worldchan
check-worldchan: | build
	$(CC) $(CFLAGS) -Iworldchan -fsyntax-only $(WCH)
	mkdir -p build/worldchan && python3 -I ../tools/worldchan/gen.py build/worldchan
	cmp build/worldchan/wc_table.c $(WCH) && cmp build/worldchan/world-channels.js ../web/world-channels.js && cmp build/worldchan/world-channels.md ../docs/world-channels.md
build/test_worldchan: $(WCN) $(CUI) $(MMP) channel/channel_manager.c $(OPR) worldchan/worldchan.h test/test_worldchan.c ../tools/worldchan/lists.tsv ../tools/worldchan/channels.tsv | build
	$(CC) $(CFLAGS) -Iworldchan $(filter %.c,$^) -o $@

# fft-windows: the spectrum's window functions (UHSDR's ui_spectrum.c, the plain build's) against their formulas and on a tone
UISPEC_SRC ?= $(dir $(OPG_SRC))../ui/lcd/ui_spectrum.c
FFTW_T = $(if $(wildcard $(UISPEC_SRC)),build/test_fftwin)
test: run-fftwin
.PHONY: run-fftwin
run-fftwin: $(FFTW_T)
	$(if $(FFTW_T),timeout 300 ./build/test_fftwin,@echo "fft windows: skipped, no $(UISPEC_SRC)")
build/test_fftwin: test/test_fftwin.c test/glue_cut.awk $(UISPEC_SRC) | build
	awk -f test/glue_cut.awk -v re='^static void UiSpectrum_FFTWindowFunction[(]' $(UISPEC_SRC) > build/fftwin_fn.c
	$(CC) $(CFLAGS) -DFFTWIN='"$(abspath build/fftwin_fn.c)"' test/test_fftwin.c -o $@ -lm

# stock-small M8: key 7 held, the snap onto a carrier: UHSDR's own sums (ui_spectrum.c) and the key's start (pmr171_uikeys_glue.c)
SNAP_UK = $(dir $(OPG_SRC))pmr171_uikeys_glue.c
SNAP_T = $(if $(wildcard $(UISPEC_SRC)),build/test_snap)
test: run-snap
.PHONY: run-snap
run-snap: $(SNAP_T)
	$(if $(SNAP_T),timeout 60 ./build/test_snap,@echo "carrier snap: skipped, no $(UISPEC_SRC)")
build/test_snap: test/test_snap.c test/glue_cut.awk $(UISPEC_SRC) $(SNAP_UK) | build
	awk -f test/glue_cut.awk -v re='^void UiSpectrum_CalculateSnap[(]' $(UISPEC_SRC) > build/snap_fn.c
	awk -f test/glue_cut.awk -v re='^static const char [*]snap_start[(]' $(SNAP_UK) >> build/snap_fn.c
	$(CC) $(CFLAGS) -DSNAP_FN='"$(abspath build/snap_fn.c)"' test/test_snap.c -o $@ -lm

# stock-small M18: the call sign on the start-up screen
STCALL_T = $(if $(wildcard $(UISPEC_SRC)),build/test_startcall)
STCALL_UI = $(dir $(OPG_SRC))../ui/ui_driver.c
STCALL_F8 = $(dir $(OPG_SRC))pmr171_ft8_glue.c
test: run-startcall
.PHONY: run-startcall
run-startcall: $(STCALL_T)
	$(if $(STCALL_T),timeout 60 ./build/test_startcall,@echo "start-up call: skipped, no $(STCALL_UI)")
build/test_startcall: test/test_startcall.c test/glue_cut.awk $(STCALL_UI) $(STCALL_F8) | build
	awk -f test/glue_cut.awk -v re='^void Pmr171Ft8_StationText[(]' $(STCALL_F8) > build/startcall_fn.c
	awk -f test/glue_cut.awk -v re='^static void Pmr171_StartupCall[(]' $(STCALL_UI) >> build/startcall_fn.c
	$(CC) $(CFLAGS) -DCALL_FN='"$(abspath build/startcall_fn.c)"' test/test_startcall.c -o $@

GPSO_SRC = $(dir $(OPG_SRC))pmr171_cat_glue.c
# stock-small M21: ABOUT's first transmission
FTX_SRC = $(dir $(OPG_SRC))pmr171_uiapps_glue.c
FTX_T = $(if $(wildcard $(FTX_SRC)),build/test_firsttx)
test: run-firsttx
.PHONY: run-firsttx
run-firsttx: $(FTX_T)
	$(if $(FTX_T),timeout 60 ./build/test_firsttx,@echo "first transmission: skipped, no $(FTX_SRC)")
build/test_firsttx: test/test_firsttx.c test/glue_cut.awk $(FTX_SRC) | build
	awk -f test/glue_cut.awk -v re='^void Pmr171About_TxPoll[(]' $(FTX_SRC) > build/firsttx_fn.c
	$(CC) $(CFLAGS) -DFTX_FN='"$(abspath build/firsttx_fn.c)"' test/test_firsttx.c -o $@

# stock-small M19: the broadcast radio by CAT
BCST_T = $(if $(wildcard $(GPSO_SRC)),build/test_broadcast)
test: run-broadcast
.PHONY: run-broadcast
run-broadcast: $(BCST_T)
	$(if $(BCST_T),timeout 60 ./build/test_broadcast,@echo "broadcast by CAT: skipped, no $(GPSO_SRC)")
build/test_broadcast: test/test_broadcast.c test/glue_cut.awk $(GPSO_SRC) cat/cat_proto.c | build
	awk -f test/glue_cut.awk -v re='^static void glue_broadcast[(]|^static void broadcast_poll[(]' $(GPSO_SRC) > build/broadcast_fn.c
	$(CC) $(CFLAGS) -DBCST_FN='"$(abspath build/broadcast_fn.c)"' -Icat -Ifmapp test/test_broadcast.c cat/cat_proto.c -o $@

# stock-small M17: where a GPS sentence goes (GPS_TRANS)
GPSO_T = $(if $(wildcard $(GPSO_SRC)),build/test_gpsout)
test: run-gpsout
.PHONY: run-gpsout
run-gpsout: $(GPSO_T)
	$(if $(GPSO_T),timeout 60 ./build/test_gpsout,@echo "GPS to the computer: skipped, no $(GPSO_SRC)")
build/test_gpsout: test/test_gpsout.c test/glue_cut.awk $(GPSO_SRC) | build
	awk -f test/glue_cut.awk -v re='^int Pmr171Cat_GpsLine[(]|^static void cat_from[(]|^static int ft817_put[(]|^static void rs232_byte[(]|^int Pmr171Cat_BtFeed[(]' $(GPSO_SRC) > build/gpsout_fn.c
	$(CC) $(CFLAGS) -DGPSO_FN='"$(abspath build/gpsout_fn.c)"' -Icat test/test_gpsout.c -o $@

# text-ahead-of-nr: the receive sound from the AGC to the speaker, UHSDR's own code cut out of audio_driver.c and audio_nr.c
# with its AGC, blanker and both noise reductions: what the CW, RTTY and PSK decoders hear, and what the speaker does.
# build/test_textnr FILE.f32 cw|rtty|psk [SECONDS]: a recording (12 kHz floats) the same way
TXNR_A = $(dir $(NB_SRC))../audio
TXNR_T = $(if $(wildcard $(NB_SRC)),build/test_textnr)
test: run-textnr
.PHONY: run-textnr
run-textnr: $(TXNR_T)
	$(if $(TXNR_T),timeout 300 ./build/test_textnr,@echo "text decoders ahead of NR: skipped, no $(NB_SRC)")
build/test_textnr: test/test_textnr.c $(wildcard test/textnr_stub/*.h) test/nb_stub/arm_math.h test/glue_cut.awk test/test_textrx.c $(TEXTRX) decrx/textrx.h $(RTTY_SEND) $(NB_SRC) $(LMSNR_SRC) $(TXNR_A)/audio_driver.c $(TXNR_A)/audio_nr.c $(TXNR_A)/audio_nr.h $(TXNR_A)/audio_agc.c $(TXNR_A)/audio_agc.h | build build/test_textrx
	mkdir -p build/textnr
	cp $(TXNR_A)/audio_agc.c $(TXNR_A)/audio_agc.h $(TXNR_A)/audio_nr.h $(NB_SRC) $(LMSNR_SRC) $(dir $(NB_SRC))pmr171_nb.h $(dir $(NB_SRC))pmr171_lmsnr.h build/textnr/
	(awk '/^typedef struct NoiseReduction/{p=1} /^\/\*const float32_t SQRT_van_hann/{exit} p{print}' $(TXNR_A)/audio_nr.c; grep '^const float32_t SQRT_von_Hann_256\[256\]' $(TXNR_A)/audio_nr.c; \
	 awk -f test/glue_cut.awk -v re='^(int|int8_t|int32_t|void) NR_(in|out)_(buffer_|has_)|^static void AudioNr_RunNoiseReduction[(].*[)]$$|^void AudioNr_HandleNoiseReduction[(]|^void spectral_noise_reduction_3 ' $(TXNR_A)/audio_nr.c) > build/textnr/nr_fns.c
	(awk '/^static float32_t NR_(decimate|interpolate)_coeffs /{p=1} p{print} p&&/};/{p=0}' $(TXNR_A)/audio_driver.c; \
	 awk -f test/glue_cut.awk -v re='^static void (AudioDriver_RxProcessor_(Rtty|Bpsk)|AudioDriver_RxProcessorNoiseReduction|RxProcessor_DemodAudioPostprocessing)[(]' $(TXNR_A)/audio_driver.c) > build/textnr/driver_fns.c
	$(CC) $(CFLAGS) -O2 -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter -Wno-sign-compare -Wno-comment -Wno-double-promotion -Itest/textnr_stub -Ibuild/textnr -Idecrx -DRTTY_SEND_BITS='"$(abspath build/rtty_send_bits.c)"' -DOLD_PSK='"$(OLD_PSK)"' \
	  test/test_textnr.c build/textnr/audio_agc.c build/textnr/pmr171_nb.c build/textnr/pmr171_lmsnr.c $(TEXTRX) -o $@ -lm

# stock-chan-gps: the levels saved with a channel (M16), and the radio's two GPS parts at the glue's own tick
CHLV_SRC = $(dir $(OPG_SRC))pmr171_chanui_glue.c
CHLV_T = $(if $(wildcard $(CHLV_SRC)),build/test_chanlevels build/test_gpsmod)
test: run-chanlevels
.PHONY: run-chanlevels
run-chanlevels: $(CHLV_T)
	$(if $(CHLV_T),timeout 60 ./build/test_chanlevels && timeout 120 ./build/test_gpsmod,@echo "channel levels, GPS part: skipped, no $(CHLV_SRC)")
build/test_chanlevels: test/test_chanlevels.c test/glue_cut.awk $(CHLV_SRC) $(CUI) $(WCN) $(MMP) channel/channel_manager.c channel/channel_manager.h chanui/chanui.h $(OPR) rxpanel/rxpanel.c | build
	awk -f test/glue_cut.awk -v re='^static int16_t lv_get[(]|^bool chanui_levels_now[(]|^static void lv_(set|apply)[(]|^static bool lv_stay[(]|^static void lv_follow[(]|^void Pmr171ChanUi_LevelsSet[(]|^int Pmr171ChanUi_OwnLevel[(]' $(CHLV_SRC) > build/chanlevels_fns.c
	$(CC) $(CFLAGS) -I$(dir $(CHLV_SRC)) -DLV_FNS='"$(abspath build/chanlevels_fns.c)"' test/test_chanlevels.c $(CUI) $(WCN) $(MMP) channel/channel_manager.c $(OPR) rxpanel/rxpanel.c -o $@
build/test_gpsmod: test/test_gpsmod.c test/glue_cut.awk gps/gps.c gps/gps.h $(dir $(OPG_SRC))pmr171_gps_glue.c | build
	awk -f test/glue_cut.awk -v re='^static void (port_start|port_stop|send_text)[(]|^void Pmr171Gps_Tick[(]' $(dir $(OPG_SRC))pmr171_gps_glue.c > build/gpsmod_fns.c
	$(CC) $(CFLAGS) -DGPS_FNS='"$(abspath build/gpsmod_fns.c)"' gps/gps.c test/test_gpsmod.c -o $@ -lm

# swr-rest: PMR171_SWR_REST at 1 beside the same meters at 0 (every other name of that object made local), and the meters' own tests at 1
SWRR_T = build/test_swr_rest build/test_meters_rest $(if $(MTRG_T),build/test_meters_glue_rest)
test: run-swrrest
.PHONY: run-swrrest
run-swrrest: $(SWRR_T)
	@for t in $(SWRR_T); do timeout 300 ./$$t || exit 1; done
build/swr_rest_was.o: test/swr_rest_was.c test/swr_rest_was.h $(MTR) meters/meters.h meters/vu_bench.h | build
	$(CC) $(CFLAGS) -c test/swr_rest_was.c -o build/swr_rest_was_all.o
	objcopy -G was_power -G was_init -G was_key -G was_feed -G was_now build/swr_rest_was_all.o $@
build/test_swr_rest: test/test_swr_rest.c build/swr_rest_was.o $(MTR) meters/meters.h meters/vu_bench.h $(TXPR) txprotect/txprotect.h tuner/tuner.c tuner/tuner.h | build
	$(CC) $(CFLAGS) -DPMR171_SWR_REST=1 -Ituner test/test_swr_rest.c build/swr_rest_was.o $(MTR) $(TXPR) tuner/tuner.c -o $@ -lm
build/test_meters_rest: $(MTR) meters/meters.h meters/vu_bench.h test/test_meters.c | build
	$(CC) $(CFLAGS) -DPMR171_SWR_REST=1 $(MTR) test/test_meters.c -o $@ -lm
build/test_meters_glue_rest: build/test_meters_glue
	$(CC) $(CFLAGS) $(VU_WAS) -DPMR171_SWR_REST=1 -Itest/mtrglue_stub -I$(dir $(MTRG_SRC)) -Ituner -DMTRG_SRC='"$(abspath build/mtrg_src.c)"' -DTXPRG_SRC='"$(abspath build/txprg_src.c)"' -Iwattset test/test_meters_glue.c $(MTR) $(TXPR) $(RXV) -o $@ -lm
