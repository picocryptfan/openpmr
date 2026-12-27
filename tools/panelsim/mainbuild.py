"""Builds tools/panelsim/main: the fork's UI with the firmware's own compiler
(arm-none-eabi-gcc, the H7 flags of uhsdr/mchf-eclipse/Makefile) as a Linux
user program for qemu-arm.  Imported by check.py; run alone it builds and lists
what failed."""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SIM = ROOT / "tools" / "panelsim"
FORK = ROOT / "uhsdr" / "mchf-eclipse"
OUT = ROOT / "build" / "panelsim" / "main"
RELAY_OUT = ROOT / "build" / "panelsim" / "main-relays"   # relays-on-2: the build with PMR171_TUNER_RELAYS
KBD_OUT = ROOT / "build" / "panelsim" / "main-kbd"   # usb-kbd-2: OUT's objects, with the real key scan, USB keyboard, PTT stop and channels list over their stand-ins
RELAY_SRC = {"pmr171_tuner_glue.c", "sim_main.c", "stubs.c"}   # the files that read the flag; the rest reused from OUT

# fork code that runs for real
FORK_COMMIT = subprocess.run(["git", "-C", str(FORK), "rev-parse", "--short=8", "HEAD"], capture_output=True, text=True,
                             stdin=subprocess.DEVNULL).stdout.strip()  # as the Makefile's PMR171_FORK_COMMIT
FORK_SRC = [
    "drivers/ui/ui_driver.c", "drivers/ui/lcd/ui_spectrum.c",   # ui_lcd_hy28.c: through main/sim_lcd.c
    "drivers/ui/lcd/ui_lcd_st7789.c", "drivers/ui/lcd/ui_lcd_hy28_fonts.c", "drivers/ui/lcd/ui_lcd_layouts.c",
    "drivers/ui/ui_configuration.c", "drivers/ui/radio_management.c", "drivers/audio/audio_filter.c",
    "drivers/pmr171/pmr171_txpolicy_glue.c", "drivers/pmr171/pmr171_mainview_glue.c", "drivers/pmr171/pmr171_scope_glue.c", "drivers/pmr171/pmr171_uikeys_glue.c", "drivers/pmr171/pmr171_uiapps_glue.c", "drivers/pmr171/pmr171_acall_glue.c", "drivers/pmr171/pmr171_swrsweep_glue.c", "drivers/pmr171/pmr171_tuner_glue.c", "drivers/pmr171/pmr171_uimodes_glue.c", "drivers/pmr171/pmr171_modekey_glue.c", "drivers/pmr171/pmr171_js8_ui.c", "drivers/pmr171/pmr171_wspr_ui.c", "drivers/pmr171/pmr171_font.c", "drivers/pmr171/pmr171_font_tables.c", "drivers/pmr171/pmr171_font_big.c", "src/uhsdr_main.c", "drivers/ui/oscillator/osc_interface.c", "misc/uhsdr_math.c",
] + sorted(str(p.relative_to(FORK)) for p in (FORK / "drivers/audio/filters").glob("*.c"))
TXPOLICY = [ROOT / "firmware/txpolicy/txpolicy.c", ROOT / "firmware/txpolicy/txpolicy_plans.c"]
MAINVIEW = [ROOT / "firmware/mainview/mainview.c", ROOT / "firmware/scope/scope.c"]  # the main view's layout table
TUNE = [ROOT / "firmware/rfpath/rfp_tune.c", ROOT / "firmware/rfpath/rfp_board.c", ROOT / "firmware/rfpath/rfp_startup.c",  # the receive tuning limits
        ROOT / "firmware/rfpath/rfpath.c"]  # fix-133-8: the relay scenes' filter selection (stubs.c)
CHANUI = [ROOT / "firmware/chansets/chansets.c", ROOT / "firmware/chanui/chanui.c", ROOT / "firmware/worldchan/worldchan.c", ROOT / "firmware/worldchan/wc_table.c", ROOT / "firmware/memmap/memmap.c", ROOT / "firmware/channel/channel_manager.c", ROOT / "firmware/oproto/oproto.c"]  # menus: channel mode's text and keys (the glue itself through main/chan.c)
UIPORT = [ROOT / "firmware" / d / (d + ".c") for d in ("scan", "uikeys", "uiapps", "settings", "uimodes", "aprsapp", "fmapp", "musicapp", "keyerapp", "acall", "cwtext", "t9")] + [ROOT / "firmware/t9/t9_words.c", ROOT / "firmware/t9/t9_noen.c", ROOT / "firmware/cwtext/ita2.c"]  # the key map, apps and mode screens
MONO = ROOT / "firmware/third_party/monocypher/src"
KEYS = [ROOT / "firmware/keyslot/keyslot.c", ROOT / "firmware/keyscreen/keyscreen.c", ROOT / "firmware/crypt/crypt.c",
        MONO / "monocypher.c", MONO / "optional/monocypher-ed25519.c"]  # the Keys screen over a RAM store (scene.c)
CAT_FILES = {"pmr171_uikeys_glue.c", "chan.c", "pmr171_uiapps_glue.c", "ui_spectrum.c"}  # built with PMR171_CAT: the link state reads (scene.c stands in)
FWUPDATE = [ROOT / "firmware/fwupdate/fwupdate.c", ROOT / "firmware/codec/spkvol.c"]  # dead-settings-3: spkvol for the glue's spkvol_hvol_load;  # the SET row's reason texts; the glue's restart is stubbed (stubs.c)
TXPROTECT = [ROOT / "firmware/txprotect/txprotect.c", ROOT / "firmware/swrsweep/swrsweep.c", ROOT / "firmware/tuner/tuner.c", ROOT / "firmware/txrefuse/txrefuse.c", ROOT / "firmware/pttpin/pttpin.c", ROOT / "firmware/txswitch/txswitch.c", ROOT / "firmware/pwrtab/pwrtab.c", ROOT / "firmware/wattset/wattset.c", ROOT / "firmware/wattstab/wattstab.c", ROOT / "firmware/eepromcal/eepromcal.c"]  # pwr-table: the power table rows (pwrtab.c reads eepromcal.c's band ids); the VSWR step at config load; the PTT release hold
JS8 = [ROOT / "firmware/js8" / n for n in ("js8_compose.c", "js8_msg.c", "js8_modem.c", "js8_run.c", "js8_station.c")]  # js8-keypad: the messages written on the radio
JS8_DIR = ROOT / "firmware/third_party/js8call"
JS8_WORDS = ROOT / "tools/js8/radio_words.txt"
JS8_TAB = OUT / "js8_tables_radio.c"   # the radio's own word list, made as its image makes it
DSP = FORK / "basesw/ovi40-h7/Drivers/CMSIS/DSP/Source"
DSP_SRC = ["TransformFunctions/arm_cfft_f32.c", "TransformFunctions/arm_cfft_radix8_f32.c",
           "TransformFunctions/arm_bitreversal2.S", "CommonTables/arm_common_tables.c",
           "CommonTables/arm_const_structs.c", "ComplexMathFunctions/arm_cmplx_mag_f32.c",
           "BasicMathFunctions/arm_scale_f32.c", "BasicMathFunctions/arm_add_f32.c",
           "BasicMathFunctions/arm_sub_f32.c", "SupportFunctions/arm_copy_f32.c",
           "MatrixFunctions/arm_mat_init_f32.c", "MatrixFunctions/arm_mat_inverse_f32.c",
           "MatrixFunctions/arm_mat_mult_f32.c", "MatrixFunctions/arm_mat_trans_f32.c",
           "FilteringFunctions/arm_fir_init_f32.c", "FilteringFunctions/arm_fir_decimate_init_f32.c",
           "FastMathFunctions/arm_sin_f32.c", "FastMathFunctions/arm_cos_f32.c"]
OWN_SRC = [SIM / "main" / n for n in ("host.c", "sim_main.c", "stubs.c", "scene.c")]

MACH = ["-mcpu=cortex-m7", "-mfloat-abi=hard", "-mfpu=fpv5-d16", "-mthumb"]
DEFS = ['-D_GNU_SOURCE', '-DTRX_ID="i40h7"', '-DTRX_NAME="OVI40H7"', "-DUI_BRD_OVI40", "-DRF_BRD_MCHF",
        "-DRF_BRD_OVI40", "-DPMR171_BOARD", "-DPMR171_PANELSIM", '-DPMR171_FORK_COMMIT="' + FORK_COMMIT + '"', "-DUSE_HAL_DRIVER", "-DFDV_ARM_MATH", "-DFREEDV_MODE_EN_DEFAULT=0",
        "-DFREEDV_MODE_1600_EN=1", "-DCODEC2_MODE_EN_DEFAULT=0", "-DCODEC2_MODE_1300_EN=1",
        "-DFREEDV_MODE_700D_EN=1", "-DCODEC2_MODE_700C_EN=1", "-DARM_MATH_CM7", "-DCORTEX_M7",
        "-DSTM32H743xx", "-D__FPU_PRESENT=1"]
# the firmware's warning set (Makefile COMPILEFLAGS) at its -O2, without -flto
WARN = ["-Wall", "-Wuninitialized", "-Wextra", "-Wno-unused-parameter", "-Wno-unused-function",
        "-Wno-sign-compare", "-Wno-format-truncation"]


# the fork's headers include uhsdr_mcu.h by a quoted name from their own folder, so
# the stub (same include guard) goes in first and the fork's copy is then skipped
PRE = ["-include", str(SIM / "stub" / "main" / "uhsdr_mcu.h")]
NO_PRE = {"eepromcal.c", *(p.name for p in JS8), JS8_TAB.name}  # pwr-table: portable cores with no HAL include, built as the firmware builds them: the header's PWR (the H7 power block) clashes with eepromcal.c's own

KBD_SRC = [FORK / "drivers/pmr171" / n for n in ("pmr171_keys_glue.c", "pmr171_usbkbd_glue.c", "pmr171_pttstop_glue.c", "pmr171_chanui_glue.c")] + \
          [FORK / "drivers/usb/host/class/HID/Src" / n for n in ("usbh_hid.c", "usbh_hid_keybd.c", "usbh_hid_parser.c")] + \
          [ROOT / "firmware" / n for n in ("keys/keys.c", "keys/keys_map.c", "keys/usbkbd.c", "chanui/chanui.c", "worldchan/worldchan.c", "worldchan/wc_table.c", "scan/scan.c", "channel/channel_manager.c", "memmap/memmap.c")] + \
          [SIM / "main" / "kbd.c"]
# every way a key can ask for TX, counted in kbd.c (a stand-in counts its own)
KBD_WRAP = ["RadioManagement_Request_TxOn", "RadioManagement_Request_TxOnKeyboard", "RadioManagement_Request_TxOnCat", "RadioManagement_Tune", "Pmr171SwrSweep_Start", "Pmr171Tuner_Busy", "Pmr171Oproto_PanelKey", "Pmr171Font_Print", "Codec_PrepareTx", "AudioManagement_SetSidetoneForDemodMode"]


def dirs(mak, var):
    t = (FORK / mak).read_text()
    block = t.split(var + " :=", 1)[1].split("\n\n", 1)[0]
    return [d.strip().rstrip("\\").strip() for d in block.splitlines()[1:] if d.strip().rstrip("\\").strip()]


def includes():
    inc = ["-I" + str(SIM / "stub" / "main"), "-I" + str(SIM / "main"),
           "-I" + str(FORK / "drivers/pmr171")]
    # Every portable module the glue may include (their header names don't clash with the fork's).
    inc += ["-I" + str(d) for d in sorted((ROOT / "firmware").iterdir())
            if d.is_dir() and d.name not in ("third_party", "test") and any(d.glob("*.h"))]
    inc += ["-I" + str(MONO), "-I" + str(MONO / "optional"), "-I" + str(ROOT / "firmware/third_party/ft8_lib")]
    inc += ["-I" + str(FORK / d) for d in dirs("include.mak", "SUBDIRS")]
    inc += ["-isystem" + str(FORK / d) for d in dirs("h7-include.mak", "HAL_SUBDIRS")]  # ST and ARM headers
    return inc


def build(relays=False):
    """Returns (ok, fork warnings, stub warnings, message).  relays: after build(), the tuner's relays driven."""
    out = RELAY_OUT if relays else OUT
    out.mkdir(parents=True, exist_ok=True)
    inc = includes()
    if not relays:
        r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/js8/gen_tables.py"), str(JS8_DIR), str(JS8_TAB), "--keep", str(JS8_WORDS)],
                           capture_output=True, text=True, stdin=subprocess.DEVNULL)
        if r.returncode != 0:
            return False, [], [], "js8 tables: " + r.stderr[-600:]
    objs, fork_w, own_w = [], [], []
    srcs = [(FORK / s, "fork") for s in FORK_SRC] + [(SIM / "main" / n, "fork") for n in ("sim_lcd.c", "chan.c")] + [(p, "fork") for p in TXPOLICY + TUNE + TXPROTECT + FWUPDATE + MAINVIEW + UIPORT + CHANUI + KEYS + JS8 + [JS8_TAB]] + \
           [(DSP / s, "dsp") for s in DSP_SRC] + [(p, "own") for p in OWN_SRC]
    for src, kind in srcs:
        if relays and src.name not in RELAY_SRC:
            objs.append(str(OUT / (src.name + ".o")))
            continue
        obj = out / (src.name + ".o")
        cmd = ["arm-none-eabi-gcc", *MACH, "-std=gnu11", "-O2", "-g", "-ffunction-sections", "-fdata-sections",
               *DEFS, *(["-DPMR171_TUNER_RELAYS"] if relays else []), *(["-DPMR171_CAT"] if src.name in CAT_FILES else []),
               # the encoder refresh counted (stubs.c)
               *(["-DUiDriver_RefreshEncoderDisplay=sim_encdisp", "-DUiDriver_FrequencyUpdateLOandDisplay=sim_lo",
                  "-DUiDriver_UpdateDemodSpecificDisplayAfterParamChange=sim_demoddisp", "-DRadioManagement_FmDevSet5khz=sim_fmdev"] if src.name == "pmr171_uiapps_glue.c" else []),
               *inc, *(WARN + (PRE if src.name not in NO_PRE else []) if kind != "dsp" else ["-w"]), "-c", str(src), "-o", str(obj)]
        r = subprocess.run(cmd, capture_output=True, text=True, stdin=subprocess.DEVNULL)
        w = [l for l in r.stderr.splitlines() if "warning:" in l]
        (fork_w if kind == "fork" else own_w).extend(w)
        if r.returncode != 0:
            return False, fork_w, own_w, "compile %s:\n%s" % (src.name, "\n".join(r.stderr.splitlines()[:12]))
        objs.append(str(obj))
    elf = out / "sim_main.elf"
    cmd = ["arm-none-eabi-gcc", *MACH, "-nostartfiles", "-Wl,--gc-sections", "-Wl,-Ttext-segment=0x10000",
           *objs, "-o", str(elf), "-lm"]
    r = subprocess.run(cmd, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        und = sorted(set(re.findall(r"undefined reference to `([^']+)'", r.stderr)))
        return False, fork_w, own_w, "link: %d undefined: %s\n%s" % (len(und), " ".join(und), r.stderr[-600:] if not und else "")
    return True, fork_w, own_w, str(elf)


def build_kbd():
    """Returns (ok, warnings, message), after build(): the usbkbd run (kbd.c)."""
    KBD_OUT.mkdir(parents=True, exist_ok=True)
    inc, objs, warn = includes(), [], []
    for src in KBD_SRC:
        obj = KBD_OUT / (src.name + ".o")
        cmd = ["arm-none-eabi-gcc", *MACH, "-std=gnu11", "-O2", "-g", "-ffunction-sections", "-fdata-sections", *DEFS, "-DPMR171_CAT",
               *inc, *WARN, *PRE, "-c", str(src), "-o", str(obj)]
        r = subprocess.run(cmd, capture_output=True, text=True, stdin=subprocess.DEVNULL)
        warn += [l for l in r.stderr.splitlines() if "warning:" in l and "/usb/host/" not in l]   # ST's files as ST wrote them
        if r.returncode != 0:
            return False, warn, "compile %s:\n%s" % (src.name, "\n".join(r.stderr.splitlines()[:12]))
        objs.append(str(obj))
    elf = KBD_OUT / "sim_main.elf"
    # the real files come first, so each wins over its stand-in in OUT (stubs.c, scene.c, chan.c)
    # OUT's objects by name: a file left there by an older build is not linked
    main = [str(OUT / (pathlib.Path(s).name + ".o")) for s in [*FORK_SRC, "sim_lcd.c", *TXPOLICY, *TUNE, *TXPROTECT, *FWUPDATE, *MAINVIEW, *UIPORT, *KEYS, *CHANUI, *JS8, JS8_TAB, "chan.c", *DSP_SRC, *OWN_SRC]]
    r = subprocess.run(["arm-none-eabi-gcc", *MACH, "-nostartfiles", "-Wl,--gc-sections", "-Wl,-Ttext-segment=0x10000", "-Wl,--allow-multiple-definition", *["-Wl,--wrap=" + w for w in KBD_WRAP],
                        *objs, *main, "-o", str(elf), "-lm"], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        und = sorted(set(re.findall(r"undefined reference to `([^']+)'", r.stderr)))
        return False, warn, "link: %d undefined: %s\n%s" % (len(und), " ".join(und), "" if und else r.stderr[-900:])
    return True, warn, str(elf)


if __name__ == "__main__":
    ok, fw, ow, msg = build()
    if ok and "--relays" in sys.argv:
        ok, fw, ow, msg = build(relays=True)
    print("fork warnings %d, own %d" % (len(fw), len(ow)))
    for l in (fw + ow)[:12]:
        print(" ", l.split("mchf-eclipse/")[-1][:200])
    print("ok" if ok else "FAIL", msg[:3000])
    sys.exit(0 if ok else 1)
