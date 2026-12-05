#!/usr/bin/env python3
"""Renders every menu row of the fork's ui_menu.c with MENU_RENDER_ONLY, as Pmr171Menu_PushPoll does for the
app's push poll, and counts the calls a render-only read must never make (they clear the scope or reload a mode).

Built like the main panelsim scenes (mainbuild.py: arm-none-eabi-gcc, the firmware's flags, host.c as the start)
and run under qemu-arm-static. ui_menu.c is the only fork file: everything else it calls is a generated stub
(functions return 0, data is zeroed), and the watched functions count their calls. UiSpectrum_Init is reached only
through UiDriver_SpectrumChangeLayoutParameters, so that caller is watched in its place, with the other calls
menu-quiet-1 put behind a change.

  ~/Work/.venv/bin/python -I tools/panelsim/menu_render.py [path/to/ui_menu.c]

Prints one line per watched function with a non-zero count and a summary; exit 0 when no row made any of them,
1 when one did, 2 when the build failed. Writes to build/panelsim/menu_render/ (gitignored).
"""
import re
import resource
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mainbuild as mb  # noqa: E402

WATCH = ["UiSpectrum_Init", "UiSpectrum_ResetSpectrum", "UiDriver_CreateTemperatureDisplay",
         "AudioManagement_LoadToneBurstMode", "UiDriver_SpectrumChangeLayoutParameters", "UiDriver_SetSpectrumMode",
         "AudioManagement_CalcSubaudibleDetFreq", "CwDecode_Filter_Set", "RadioManagement_TcxoSetMode",
         "RadioManagement_TcxoSetUnit"]
OVERRIDE = {"UiDriver_GetSpectrumMode": 3}  # SPECTRUM_DUAL: 0 is below the row's range, so a stub's 0 is clamped each read
ROWS = 2048          # every select id the menu's enums can hold; unknown ids take the switch's default
CALLS = {"R_ARM_THM_CALL", "R_ARM_THM_JUMP24", "R_ARM_THM_JUMP19", "R_ARM_CALL", "R_ARM_JUMP24"}

MAIN = r"""
#include <stdio.h>
#include <stdint.h>
typedef int MenuProcessingMode_t;
void UiMenu_UpdateItem(uint16_t select, MenuProcessingMode_t mode, int pos, int var, char* options,
                       const char** txt_ptr_ptr, uint32_t* clr_ptr);
%(externs)s
long host_sys(long n, long a, long b, long c, long d, long e, long f);
void host_exit(int code);
static void fault(int sig) { host_exit(200 + sig); }  /* a row that faults ends inside the guest: no host crash, no core */
static void catch_faults(void)
{
    struct { void (*h)(int); unsigned long flags; void* restorer; unsigned long mask[2]; } sa = { fault, 0, 0, { 0, 0 } };
    static const int sigs[] = { 4, 7, 8, 11 };   /* SIGILL, SIGBUS, SIGFPE, SIGSEGV */
    for (unsigned i = 0; i < 4; i++) host_sys(174 /* rt_sigaction */, sigs[i], (long)&sa, 0, 8, 0, 0);
}
static unsigned long watched(int row)
{
    unsigned long bad = 0;
%(prints)s
    return bad;
}
int main(int argc, char** argv)
{
    (void)argc; (void)argv;
    unsigned long bad = 0, rows_bad = 0, faulted = 0;
    for (unsigned s = 0; s < %(rows)d; s++)  /* each row in a child of its own: zeroed state, and a fault ends one row */
    {
        fflush(stdout);
        long pid = host_sys(2 /* fork */, 0, 0, 0, 0, 0, 0);
        if (pid == 0)
        {
            catch_faults();
            char options[64] = { 0 };
            const char* txt = NULL;
            uint32_t clr = 0;
            /* the first read settles a zeroed value below the row's minimum (the helper clamps it, as a config
               load would have); the second is the push poll's read of a value in range, and is the one counted */
            UiMenu_UpdateItem((uint16_t)s, 0 /* MENU_RENDER_ONLY */, 0, 0, options, &txt, &clr);
%(resets)s
            UiMenu_UpdateItem((uint16_t)s, 0 /* MENU_RENDER_ONLY */, 0, 0, options, &txt, &clr);
            unsigned long n = watched(s);
            fflush(stdout);
            host_exit(n > 100 ? 100 : (int)n);
        }
        int st = 0;
        host_sys(114 /* wait4 */, pid, (long)&st, 0, 0, 0, 0);
        int code = (st >> 8) & 0xff;
        if ((st & 0x7f) || code >= 200) { if (faulted++ < 8) printf("  row %%u faulted (signal %%d)\n", s, (st & 0x7f) ? (st & 0x7f) : code - 200); }
        else if (code) { bad += code; rows_bad++; }
    }
    printf("menu_render: %%d rows, %%lu faulted, %%lu render-only calls that must not happen in %%lu rows\n",
           %(rows)d, faulted, bad, rows_bad);
    fflush(stdout);
    return bad ? 1 : 0;
}
"""


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, stdin=subprocess.DEVNULL)


def cc(src, obj, extra):
    r = run(["arm-none-eabi-gcc", *mb.MACH, "-O2", "-ffunction-sections", "-fdata-sections", *extra,
             "-c", str(src), "-o", str(obj)])
    if r.returncode != 0:
        sys.exit(print("FAIL compile %s:\n%s" % (Path(src).name, "\n".join(r.stderr.splitlines()[:12]))) or 2)


def main():
    menu = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else mb.FORK / "drivers/ui/menu/ui_menu.c"
    out = mb.ROOT / "build/panelsim/menu_render"
    out.mkdir(parents=True, exist_ok=True)
    inc = ["-I" + str(mb.FORK / "drivers/ui/menu")] + mb.includes()
    cc(menu, out / "ui_menu.o", ["-std=gnu11", *mb.DEFS, "-DPMR171_CAT", *inc, "-w", *mb.PRE])  # as the pmr171 image
    (out / "main.c").write_text(MAIN % {
        "rows": ROWS, "externs": "\n".join("extern unsigned long cnt_%s;" % w for w in WATCH),
        "resets": "\n".join("            cnt_%s = 0;" % w for w in WATCH),
        "prints": "\n".join('    if (cnt_%s) { printf("  row %%d: %s %%lu\\n", row, cnt_%s); bad += cnt_%s; }' % (w, w, w, w)
                            for w in WATCH)})
    cc(out / "main.c", out / "main.o", ["-w"])
    cc(mb.SIM / "main/host.c", out / "host.o", ["-w", "-I" + str(mb.SIM / "main")])
    objs = [str(out / n) for n in ("ui_menu.o", "main.o", "host.o")]
    link = ["arm-none-eabi-gcc", *mb.MACH, "-nostartfiles", "-Wl,--gc-sections", "-Wl,-Ttext-segment=0x10000"]
    r = run(link + objs + ["-o", str(out / "probe.elf"), "-lm"])
    missing = sorted(set(re.findall(r"undefined reference to `([^']+)'", r.stderr)) - set(WATCH) - {"cnt_" + w for w in WATCH})
    relocs = run(["arm-none-eabi-readelf", "-rW", str(out / "ui_menu.o")]).stdout
    funcs = {m.group(2) for m in re.finditer(r"^\S+\s+\S+\s+(\S+)\s+\S+\s+(\S+)", relocs, re.M) if m.group(1) in CALLS}
    stub = ["unsigned long cnt_%s; int %s(void) { cnt_%s++; return 0; }" % (w, w, w) for w in WATCH]
    for s in missing:
        if s in OVERRIDE:
            stub.append("int %s(void) { return %d; }" % (s, OVERRIDE[s]))
            continue
        stub.append("int %s(void) { return 0; }" % s if s in funcs else
                    "unsigned char %s[262144] __attribute__((aligned(64)));" % s)
    (out / "stubs.c").write_text("\n".join(stub) + "\n")
    cc(out / "stubs.c", out / "stubs.o", ["-w", "-fno-builtin"])
    r = run(link + objs + [str(out / "stubs.o"), "-o", str(out / "menu_render.elf"), "-lm"])
    if r.returncode != 0:
        sys.exit(print("FAIL link:\n" + r.stderr[-1500:]) or 2)
    print("built %s: %d stubs (%d functions)" % (menu.name, len(missing), len(set(missing) & funcs)))
    r = subprocess.run(["qemu-arm-static", str(out / "menu_render.elf")], stdin=subprocess.DEVNULL, timeout=120,
                       preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))  # never a core dump
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
