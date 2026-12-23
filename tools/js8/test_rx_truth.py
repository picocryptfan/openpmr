# SPDX-License-Identifier: GPL-3.0-or-later
"""rx_truth.py keeps what was received private: no folder in a git work tree, nothing another user can read; and it
rebuilds JS8Call's decoder when its sources change."""
import os
import subprocess
import sys

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rx_truth as R  # noqa: E402

TOOL = os.path.abspath(R.__file__)


def run(work):
    return subprocess.run([sys.executable, '-I', TOOL, '--work', str(work), '--boost', '/nonexistent'],
                          capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)


@pytest.fixture
def trees(tmp_path):
    """a repository, a second work tree of it, whose .git is a file, and a plain folder"""
    git = ['git', '-c', 'user.name=t', '-c', 'user.email=t@example.invalid']
    main, other = tmp_path / 'main', tmp_path / 'other'
    subprocess.run(git + ['init', '-q', str(main)], check=True)
    subprocess.run(git + ['-C', str(main), 'commit', '-q', '--allow-empty', '-m', 'x'], check=True)
    subprocess.run(git + ['-C', str(main), 'worktree', 'add', '-q', str(other)], check=True, capture_output=True)
    (tmp_path / 'plain').mkdir(mode=0o700)
    return tmp_path


def test_refuses_any_work_tree(trees):
    (trees / 'link').symlink_to(trees / 'main')
    for w in ('main', 'main/a/b', 'other', 'other/a', 'link/a', 'plain/../other/a'):
        p = run(trees / w)
        assert p.returncode == 2 and 'work tree' in p.stderr, (w, p.stderr)
    assert not (trees / 'main' / 'a').exists() and not (trees / 'other' / 'a').exists()
    assert run(os.path.join(R.ROOT, 'build', 'x')).returncode == 2
    assert R.work_tree(trees / 'plain' / 'new') is None


def test_refuses_a_folder_others_read(trees):
    (trees / 'plain').chmod(0o755)
    p = run(trees / 'plain')
    assert p.returncode == 2 and 'chmod 700' in p.stderr, p.stderr


def test_files_are_the_users_only(trees):
    old = os.umask(0o022)
    try:
        f = trees / 'plain' / 'x.json'
        f.write_text('old')
        f.chmod(0o644)                                 # one an earlier version left
        for name in ('x.json', 'new.json'):
            with R.private(str(trees / 'plain' / name)) as o:
                o.write('new')
            assert (trees / 'plain' / name).stat().st_mode & 0o777 == 0o600
            assert (trees / 'plain' / name).read_text() == 'new'
    finally:
        os.umask(old)


def test_rebuilds_when_js8call_changes(tmp_path, monkeypatch):
    call, src, out = tmp_path / 'js8call', tmp_path / 'rx_ref.cpp', str(tmp_path / 'rx_ref')
    call.mkdir()
    for f in (call / 'JS8.cpp', call / 'commons.h', src):
        f.write_text('1')
    monkeypatch.setattr(R, 'CALL', str(call))
    s = R.sum_of(str(src))
    assert not R.current(out, s)
    open(out, 'w').close()
    R.built(out, s)
    assert R.current(out, R.sum_of(str(src)))
    for f in (call / 'commons.h', src):                 # with the old time kept, as a checkout may
        t = f.stat()
        f.write_text('2')
        os.utime(f, (t.st_atime, t.st_mtime - 100))
        n = R.sum_of(str(src))
        assert n != s and not R.current(out, n)
        s = n
