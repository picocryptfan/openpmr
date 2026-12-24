"""A test never reaches a real radio (tools/testguard.py): with the stand-in openocd gone, its folder gone or
PATH empty, every row refuses, and no other openocd is ever run (a tripwire on PATH records any call)."""

import importlib.util
import os
import shlex
import shutil
import subprocess
import sys
import time
import types

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_run import HERE, VT, Rig, app, load_run, make_elf, record_hash  # noqa: E402

ROWS = [["probe"], ["save-poll"], ["watch", "--set", "encoder"], ["screen", "--write"], ["restore-app", "--write"],
        ["restore-store", "--write"], ["restore-all", "--write"], ["flash-boot-test", "ELF", "--write"]]


@pytest.fixture
def rig(tmp_path):
    """The rig with a tripwire openocd after the stand-in on PATH, where the real one was."""
    r = Rig(tmp_path)
    trip = tmp_path / "trip"
    trip.mkdir()
    r.tripped = tmp_path / "tripped"
    for name in ("openocd", "JLinkExe", "rigctl"):
        (trip / name).write_text("#!/bin/sh\necho \"$0 $*\" >>%s\nexit 1\n" % shlex.quote(str(r.tripped)))
        (trip / name).chmod(0o755)
    r.env["PATH"] = "%s:%s:%s" % (r.bindir, r.path, trip)
    r.trip = trip
    return r


def gone(rig, how):
    if how == "stand-in gone":
        (rig.bindir / "openocd").unlink()
    elif how == "folder gone":
        shutil.rmtree(rig.bindir)
    elif how == "PATH empty":
        shutil.rmtree(rig.bindir)
        rig.env["PATH"] = ""
    elif how == "not named":
        rig.env["OPENPMR_TEST_OPENOCD"] = ""
        (rig.bindir / "openocd").unlink()
    else:                                  # named, but it isn't the stand-in
        rig.env["OPENPMR_TEST_OPENOCD"] = str(rig.trip / "openocd")
        (rig.bindir / "openocd").unlink()


@pytest.mark.parametrize("how", ["stand-in gone", "folder gone", "PATH empty", "not named", "not the stand-in"])
@pytest.mark.parametrize("row", ROWS, ids=lambda r: r[0])
def test_no_standin_refuses_and_runs_nothing(rig, row, how):
    record_hash(rig)
    before = rig.flash.read_bytes()
    elf = make_elf(rig.tmp / "boot.elf", [(0x08020000, app(100))])
    gone(rig, how)
    p = rig.run(*[str(elf) if a == "ELF" else a for a in row])
    assert not rig.tripped.exists(), rig.tripped.read_text()
    assert p.returncode == 2 and "refused: in a test, and " in p.stdout, p.stdout + p.stderr
    assert rig.calls() == [] and rig.flash.read_bytes() == before


@pytest.mark.parametrize("row", [["restore-app", "--write"], ["save-poll"], ["watch", "--set", "encoder"],
                                 ["screen", "--write"]], ids=lambda r: r[0])
def test_standin_gone_between_sessions(rig, row):
    """The guards' session runs, then the stand-in goes: the row's own session refuses."""
    record_hash(rig)
    before = rig.flash.read_bytes()
    oc = rig.bindir / "openocd"
    oc.write_text(oc.read_text().replace("exec ", "/bin/rm -f %s\nexec " % shlex.quote(str(oc)), 1))
    if row[0] == "screen":                 # it wants the ELF and the TX state in it before the guards
        nm = rig.bindir / "arm-none-eabi-nm"
        nm.write_text("#!/bin/sh\necho '%s'\n" % "\n".join("2400%04x 00000010 B %s" % (0x100 * i, s) for i, s in enumerate(
            ("pmr171_txlast", "pmr171_rfpath_model", "pmr171_scrhold"), 1)))
        nm.chmod(0o755)
        row = row + [str(make_elf(rig.tmp / "boot.elf", [(0x08020000, app(100))]))]
    p = rig.run(*row)
    assert not rig.tripped.exists(), rig.tripped.read_text()
    assert p.returncode == 2 and "is not there" in p.stdout, p.stdout + p.stderr
    assert len(rig.calls()) == 1 and rig.flash.read_bytes() == before


def test_rig_path_holds_no_real_probe_program(tmp_path):
    env = Rig(tmp_path).environ()
    assert shutil.which("openocd", path=env["PATH"]) == env["OPENPMR_TEST_OPENOCD"]
    for name in ("JLinkExe", "JLinkGDBServer", "st-flash", "dfu-util", "rigctl", "adb"):
        assert shutil.which(name, path=env["PATH"]) is None, name


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


@pytest.mark.parametrize("name", ["openocd", "JLinkExe", "adb"])
def test_any_probe_program_is_only_a_named_script(monkeypatch, tmp_path, name):
    """In pytest's own process; PATH unset too, where shutil.which falls back to the system's folders."""
    run = load_run()
    var = "OPENPMR_TEST_" + name.upper()
    monkeypatch.delenv(var, raising=False)
    monkeypatch.delenv("PATH")
    binary = tmp_path / name
    binary.write_bytes(b"\x7fELF" + b"\0" * 60 + b"#!standin_openocd.py")      # a binary that holds the marks
    binary.chmod(0o755)
    for v in (None, name, str(tmp_path / "none"), str(binary)):
        if v is not None:
            monkeypatch.setenv(var, v)
        with pytest.raises(run.Refused, match="in a test"):
            run.probe_exe(name)


MARKS = ("PYTEST_CURRENT_TEST", "PYTEST_VERSION", "OPENPMR_TEST")
ORPHAN = """import os, subprocess, sys, time
p = os.getpid()
if os.fork():
    os._exit(0)
end = time.monotonic() + 20
while os.getppid() == p:
    if time.monotonic() > end:
        sys.exit(1)
    time.sleep(0.01)
d = sys.argv[1]
with open(d + "/out", "w") as o, open(d + "/err", "w") as e:
    r = subprocess.run(sys.argv[2:], stdin=subprocess.DEVNULL, stdout=o, stderr=e, timeout=60)
with open(d + "/rc.tmp", "w") as f:
    f.write(str(r.returncode))
os.rename(d + "/rc.tmp", d + "/rc")
"""


def outside(tmp, argv, env):
    """argv run as a person's command is: no mark in its environment, and no pytest above it (its parent has ended)."""
    d = tmp / ("outside-%d" % time.monotonic_ns())
    d.mkdir()
    env = {k: v for k, v in env.items() if k not in MARKS and not k.startswith("OPENPMR_TEST_")}
    subprocess.run(["/usr/bin/env", "-u", "OPENPMR_TEST", sys.executable, "-I", "-c", ORPHAN, str(d), *argv], env=env,   # conftest.py marks every child
                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
    end = time.monotonic() + 60
    while not (d / "rc").exists():
        assert time.monotonic() < end, "no end in 60 s: " + (d / "err").read_text() if (d / "err").exists() else "none"
        time.sleep(0.05)
    return types.SimpleNamespace(returncode=int((d / "rc").read_text()), stdout=(d / "out").read_text(),
                                 stderr=(d / "err").read_text())


@pytest.mark.parametrize("probe", ["yes", None])
def test_a_real_run_goes_through_the_computers_own_guard(rig, probe):
    """A computer can put its own openocd first on PATH, a script that refuses unless OPENPMR_PROBE=yes is set and
    then runs the real one. Outside a test the tools take it as openocd, and the variable reaches it."""
    g = rig.tmp / "guard"
    g.mkdir()
    (g / "openocd").write_text("#!/bin/sh\n[ \"$OPENPMR_PROBE\" = yes ] || { echo \"Error: openocd refused: OPENPMR_PROBE\" "
                               ">&2; exit 97; }\nexec %s \"$@\"\n" % shlex.quote(str(rig.bindir / "openocd")))
    (g / "openocd").chmod(0o755)
    env = dict(rig.environ(), PATH="%s:%s:%s" % (g, rig.path, rig.trip))
    env.pop("OPENPMR_PROBE", None)
    if probe:
        env["OPENPMR_PROBE"] = probe
    p = outside(rig.tmp, rig.argv("probe"), env)
    assert not rig.tripped.exists()
    if probe:
        assert p.returncode == 0 and len(rig.calls()) == 1, p.stdout + p.stderr
    else:
        assert p.returncode != 0 and "openocd refused: OPENPMR_PROBE" in p.stdout and rig.calls() == [], p.stdout


def test_started_at_a_test_files_import_or_with_a_bare_environment(rig):
    """pytest is above the process and nothing in its environment says so: found through /proc."""
    f = rig.tmp / "test_at_import.py"
    f.write_text("import subprocess\nr = subprocess.run(%r, env=%r, stdin=subprocess.DEVNULL, capture_output=True, "
                 "text=True)\nopen(%r, 'w').write('%%d ' %% r.returncode + r.stdout + r.stderr)\ndef test_x(): pass\n"
                 % (["/bin/sh", "-c", '"$@"; exit $?', "sh"] + rig.argv("probe"),
                    {"PATH": str(rig.trip), "HOME": str(rig.tmp), "PMR171_SWD_PROC": str(rig.proc)}, str(rig.tmp / "said")))
    env = {k: v for k, v in rig.environ().items() if k not in MARKS}
    subprocess.run([sys.executable, "-I", "-m", "pytest", "-q", "-p", "no:cacheprovider", "--collect-only", str(f)], env=env,
                   cwd=rig.tmp, stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
    said = (rig.tmp / "said").read_text()
    assert not rig.tripped.exists(), rig.tripped.read_text()
    assert said.startswith("2 ") and "refused: in a test, and " in said, said


def guard(monkeypatch, tmp_path, above=()):
    """testguard as a process with no mark of its own sees it: pytest not loaded, and /proc holding `above`, the
    processes above it, nearest first, each (argv, environment)."""
    t = load("testguard_alone", str(HERE.parent / "testguard.py"))
    for m in MARKS:
        monkeypatch.delenv(m, raising=False)
    t.sys = types.SimpleNamespace(modules={})
    proc, pid = tmp_path / "proc-above", os.getppid()
    (proc / str(os.getpid())).mkdir(parents=True)
    (proc / str(os.getpid()) / "status").write_text("PPid:\t%d\n" % pid)
    for i, (argv, env) in enumerate(above):
        d = proc / str(pid)
        d.mkdir()
        pid = 900000000 + i
        (d / "status").write_text("Name:\tx\nPPid:\t%d\n" % (pid if i + 1 < len(above) else 1))
        (d / "cmdline").write_bytes(b"".join(a.encode() + b"\0" for a in argv))
        (d / "environ").write_bytes(b"".join(b"%s=%s\0" % (k.encode(), v.encode()) for k, v in env.items()))
    t.PROC = str(proc)
    return t


def test_each_mark_alone_makes_a_test(monkeypatch, tmp_path):
    t = guard(monkeypatch, tmp_path)
    assert not t.in_test()
    for m in MARKS:
        monkeypatch.setenv(m, "1")
        assert t.in_test(), m
        monkeypatch.delenv(m)
    t.sys.modules["pytest"] = None
    assert t.in_test()


@pytest.mark.parametrize("argv,env,want", [
    (["python3", "-I", "-m", "pytest", "-q", "tools/swd"], {}, True),
    (["/usr/bin/python3", "/home/x/.venv/bin/pytest", "-q"], {}, True),
    (["/usr/bin/py.test"], {}, True),
    (["python3", "-Impytest"], {}, True),
    (["python3", "/usr/lib/python3/site-packages/pytest/__main__.py"], {}, True),
    (["python3", "x.py"], {"PYTEST_CURRENT_TEST": "t (call)"}, True),
    (["python3", "x.py"], {"OPENPMR_TEST": "1"}, True),
    (["python3", "x.py"], {"OPENPMR_TEST": "", "NOT_PYTEST_VERSION": "9"}, False),
    (["bash", "-c", "echo pytest; tools/swd/run.py probe"], {}, False),
    (["python3", "tools/swd/run.py", "--runs-dir", "/tmp/pytest-of-x/pytest-0/t"], {}, False),
])
def test_a_process_above_that_is_pytest(monkeypatch, tmp_path, argv, env, want):
    t = guard(monkeypatch, tmp_path, [(["sh", "run.sh"], {}), (argv, env), (["bash"], {})])
    assert t.in_test() is want


CHILD = [sys.executable, "-I", "-c", "import os; print(os.environ.get('OPENPMR_TEST'), os.environ.get('OPENPMR_REAL'))"]


def test_every_child_of_a_test_is_marked(monkeypatch):
    """conftest.py's mark: whatever environment a test gives a child, as nothing else tells it off Linux."""
    for env in (None, {}, {"OPENPMR_TEST": ""}, {"PATH": "/usr/bin"}):
        assert subprocess.run(CHILD, env=env, capture_output=True, text=True).stdout.split() == ["1", "None"], env
        assert subprocess.check_output(CHILD, env=env, text=True).split() == ["1", "None"], env


@pytest.mark.parametrize("folder", ["tools/swd", "tools/usbctl", "development/hw-dump", "pmr171/tests"])
def test_every_folder_that_starts_the_tools_marks_its_children(tmp_path, folder):
    """Its conftest.py alone, with OPENPMR_REAL=1 left in the shell."""
    code = ("import runpy, subprocess, sys; runpy.run_path(%r); "
            "print(subprocess.check_output(%r, env={}, text=True), subprocess.check_output(%r, text=True))"
            % (str(HERE.parent.parent / folder / "conftest.py"), CHILD, CHILD))
    p = outside(tmp_path, [sys.executable, "-I", "-c", code], dict(os.environ, OPENPMR_REAL="1"))
    assert p.stdout.split() == ["1", "None"] * 2, p.stdout + p.stderr


def test_without_proc_nothing_real_until_it_is_asked_for(monkeypatch, tmp_path):
    """macOS and Windows: no /proc, so a process with no mark can't be told from a test's."""
    t = guard(monkeypatch, tmp_path)
    t.PROC = str(tmp_path / "no proc here")
    for v in (None, "", "0", "yes"):
        monkeypatch.delenv(t.REAL, raising=False)
        if v is not None:
            monkeypatch.setenv(t.REAL, v)
        assert t.in_test(), v
        for ask in (lambda: t.exe("openocd"), lambda: t.port(str(tmp_path / "COM3")), lambda: t.rigctl(str(tmp_path / "COM3"))):
            with pytest.raises(t.Refused, match="can't tell on this system .*OPENPMR_REAL=1"):
                ask()
    monkeypatch.setenv(t.REAL, "1")
    monkeypatch.setenv("PATH", str(tmp_path))
    assert not t.in_test() and t.exe("openocd") is None and t.port("COM3") == "COM3"
    for m in MARKS:                                  # a mark wins
        monkeypatch.setenv(m, "1")
        with pytest.raises(t.Refused, match="^in a test, and "):
            t.exe("openocd")
        monkeypatch.delenv(m)


def test_adb_on_path_is_never_run(rig, monkeypatch):
    """txrows.adb's own lookup, with an adb on PATH."""
    adb = rig.trip / "adb"
    shutil.copy(rig.trip / "rigctl", adb)
    monkeypatch.setenv("PATH", "%s:%s" % (rig.trip, os.environ["PATH"]))
    monkeypatch.delenv("OPENPMR_TEST_ADB", raising=False)
    monkeypatch.syspath_prepend(str(HERE))
    tx = load("pmr171_txrows_guard", str(HERE / "txrows.py"))
    with pytest.raises(Exception, match="in a test"):
        tx.adb("MADEUP", "shell", "true")
    assert not rig.tripped.exists()


@pytest.mark.parametrize("line", ["exec /usr/bin/openocd \"$@\"", "exec openocd \"$@\"", "PATH=/usr/bin; openocd \"$@\""])
def test_a_standin_that_names_openocd_itself_is_refused(monkeypatch, tmp_path, line):
    run = load_run()
    f = tmp_path / "openocd"
    f.write_text("#!/bin/sh\n# in place of standin_openocd.py\n%s\n" % line)
    f.chmod(0o755)
    monkeypatch.setenv("OPENPMR_TEST_OPENOCD", str(f))
    with pytest.raises(run.Refused, match="is not a stand-in"):
        run.probe_exe("openocd")


@pytest.mark.parametrize("text, ok", [
    ('#!/bin/sh\nexec /usr/bin/openocd -c "adapter driver dummy" "$@"\n', True),
    ('#!/bin/sh\nexec /usr/bin/openocd "$@" -c "adapter driver dummy"\n', False),
    ('#!/bin/sh\nexec /usr/bin/openocd -c "adapter driver hla" "$@"\n', False),
    ('#!/bin/sh\nexec /usr/bin/openocd -f x.cfg -c "adapter driver dummy" "$@"\n', False),
    ('#!/bin/sh\n/usr/bin/openocd "$@"\nexec /usr/bin/openocd -c "adapter driver dummy" "$@"\n', False),
    ('#!/bin/sh\nexec /usr/bin/openocd -c "adapter driver dummy" "$@"\nopenocd "$@"\n', False)])
def test_the_real_openocd_only_with_the_dummy_adapter_first(monkeypatch, tmp_path, text, ok):
    """test_screen.py runs the real program with no probe: that script whole, and nothing near it."""
    run = load_run()
    f = tmp_path / "ocd-dummy"
    f.write_text(text)
    f.chmod(0o755)
    monkeypatch.setenv("OPENPMR_TEST_OPENOCD", str(f))
    if ok:
        assert run.probe_exe("openocd") == str(f)
    else:
        with pytest.raises(run.Refused, match="is not a stand-in"):
            run.probe_exe("openocd")


def test_a_link_to_a_pty_gives_the_pty(tmp_path):
    """Not the link: it could point at a real port by the time it is opened."""
    t = load("testguard_port", str(HERE.parent / "testguard.py"))
    m, s = os.openpty()
    try:
        (tmp_path / "radio").symlink_to(os.ttyname(s))
        assert t.port(str(tmp_path / "radio")) == os.ttyname(s)
    finally:
        os.close(m)
        os.close(s)


@pytest.mark.parametrize("own", [True, False])
def test_screen_talks_only_to_the_openocd_it_started(monkeypatch, tmp_path, own):
    """Something answers on the port. Only when this openocd's own log says it listens there is it spoken to."""
    sc = load("pmr171_screen_own", str(HERE / "screen.py"))
    f = tmp_path / "openocd"
    f.write_text("#!%s\n# standin_openocd.py's place\nimport socket, sys\n"
                 "port = int([a for a in sys.argv if a.startswith('tcl_port ')][0].split()[1])\n"
                 "s = socket.create_server(('127.0.0.1', port))\n"
                 "print('Info : Listening on port %%d for tcl connections' %% (port if %r else port + 1), flush=True)\n"
                 "s.settimeout(20)\nc, _ = s.accept()\n"
                 "open(%r, 'w').write('spoken to')\n"
                 "while c.recv(4096): c.sendall(b'ok\\x1a')\n" % (sys.executable, own, str(tmp_path / "spoken")))
    f.chmod(0o755)
    monkeypatch.setenv("OPENPMR_TEST_OPENOCD", str(f))
    if own:
        bus = sc.OcdTcl(str(f), ["-c", "tcl_port disabled"], str(tmp_path / "log"), connect_s=15)
        assert bus.cmd("x") == "ok"
        bus.close()
    else:
        with pytest.raises(sc.RunError, match="did not open"):
            sc.OcdTcl(str(f), ["-c", "tcl_port disabled"], str(tmp_path / "log"), connect_s=2)
    assert (tmp_path / "spoken").exists() is own


def test_outside_a_test_the_lookup_is_path(tmp_path):
    """A real run is as it was: the first on PATH, no variable read."""
    f = tmp_path / "openocd"
    f.write_text("#!/bin/sh\nexit 9\n")
    f.chmod(0o755)
    code = ("import sys; sys.path.insert(0, %r); import testguard as t; "
            "print(t.exe('openocd'), t.port('/dev/ttyACM0'), t.rigctl('/dev/ttyACM0'))" % str(HERE.parent))
    p = outside(tmp_path, [sys.executable, "-I", "-c", code], {"PATH": str(tmp_path)})
    assert p.stdout.split() == [str(f), "/dev/ttyACM0", "rigctl"], p.stderr


def test_screen_link_takes_only_the_standin(monkeypatch, tmp_path):
    sc = load("pmr171_screen_guard", str(HERE / "screen.py"))
    monkeypatch.setattr(sc.subprocess, "Popen", lambda *a, **k: pytest.fail("started %r" % (a,)))
    monkeypatch.setenv("OPENPMR_TEST_OPENOCD", str(Rig(tmp_path).bindir / "openocd"))
    with pytest.raises(sc.Refused, match="not the stand-in"):
        sc.OcdTcl("/usr/bin/openocd", ["-c", "tcl_port disabled"], str(tmp_path / "log"))


def test_link_opens_only_a_pty(tmp_path):
    """link.py on a path that is no pty, and on a link to one: refused before the open."""
    fake = tmp_path / "ttyACM0"
    fake.write_bytes(b"")
    (tmp_path / "link").symlink_to(fake)
    for port in (str(fake), str(tmp_path / "link")):        # never a real port's name: with the guard gone it would open
        p = subprocess.run([sys.executable, str(HERE / "link.py"), "state"], env=dict(os.environ, LINK_PORT=port),
                           capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
        assert p.returncode == 1 and "is not a pty" in p.stderr, p.stderr


def words(sp, rv, n=100):
    return sp.to_bytes(4, "little") + rv.to_bytes(4, "little") + b"\x01" * (n - 8)


@pytest.mark.parametrize("img,why", [
    (b"\x01" * 100, "stack pointer 0x01010101"),
    (b"\xff" * 100, "stack pointer 0xffffffff"),
    (VT[:4], "stack pointer 0x00000000"),
    (words(0x23FFFFF8, 0x08020021), "stack pointer 0x23fffff8"),
    (words(0x24100000, 0x08020021), "stack pointer 0x24100000"),
    (words(0x2407FFF8, 0x08020020), "reset vector 0x08020020"),      # not Thumb
    (words(0x2407FFF8, 0x08020005), "reset vector 0x08020005"),      # in the table's first two words
    (words(0x2407FFF8, 0x08020065), "reset vector 0x08020065"),      # just past the image
    (words(0x2407FFF8, 0x08000021), "reset vector 0x08000021"),      # the bootloader's sector
])
def test_elf_without_a_vector_table_is_refused(rig, img, why):
    record_hash(rig)
    before = rig.flash.read_bytes()
    elf = make_elf(rig.tmp / "bad.elf", [(0x08020000, img)])
    for extra in ([], ["--dry-run"]):
        p = rig.run("flash-boot-test", str(elf), "--write", *extra)
        assert p.returncode == 2 and "no valid vector table: " + why in p.stdout, p.stdout
    assert rig.calls() == [] and rig.flash.read_bytes() == before


@pytest.mark.parametrize("row", ["restore-app", "restore-all"])
def test_backup_without_a_vector_table_is_refused(rig, row):
    d = bytearray(rig.backup.read_bytes())
    d[0x20000:0x20008] = b"\x11" * 8
    rig.backup.write_bytes(bytes(d))
    rig.runs.mkdir()
    (rig.runs / "backup.sha256").write_text(__import__("hashlib").sha256(d).hexdigest() + "\n")
    p = rig.run(row, "--write")
    assert p.returncode == 2 and "the backup's app has no valid vector table" in p.stdout, p.stdout
    assert rig.calls() == []


def test_vector_table_edges_pass():
    run = load_run()
    for sp, rv in ((0x24000000, 0x08020009), (0x240FFFFC, 0x08020063), (0x2407FFF8, 0x08020021)):
        run.check_vectors(0x08020000, words(sp, rv), "x")
    assert isinstance(run, types.ModuleType)
