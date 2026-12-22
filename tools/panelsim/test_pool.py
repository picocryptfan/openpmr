#!/usr/bin/env python3
"""check.py's scene pool: results in order, and a worker killed part-way fails its scene and the rest at once,
never a hang (Aram's review of ff5d6372). No sim, no build: a few seconds. Exit 1 when a case fails."""
import os
import pathlib
import signal
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import check  # noqa: E402


def fake(job):
    scene = job[0]
    if scene == "die":
        os.kill(os.getpid(), signal.SIGKILL)
    if scene == "slow":
        time.sleep(1)
    return scene, [f"{scene}: ok"], 0, None, [], None


def main():
    bad = 0
    got = [r[0] for r in check.scene_results([(s, None, None) for s in ("slow", "a", "b", "c", "d", "e")], fake)]
    ok = got == ["slow", "a", "b", "c", "d", "e"]
    print(f"{'ok  ' if ok else 'FAIL'} results in the jobs' order: {got}")
    bad += not ok
    t = time.monotonic()
    res = list(check.scene_results([(s, None, None) for s in ("a", "die", "b", "c")], fake))
    dt = time.monotonic() - t
    fails = {r[0]: r[2] for r in res}
    ok = len(res) == 4 and fails["die"] == 1 and dt < 30 and "worker ended" in " ".join(res[1][1])
    print(f"{'ok  ' if ok else 'FAIL'} a killed worker fails its scene in {dt:.1f} s, no hang: {fails}")
    bad += not ok
    print(f"{2 - bad} of 2 ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
