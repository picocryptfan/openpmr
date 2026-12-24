"""Every test here gets its own radio lock (tools/radiolock.py), never the real one: a test run
must not wait on the radio, nor hold it while a real run waits. Every process a test here starts is
marked as a test's (tools/testguard.py), on every system."""
import os
import sys

import pytest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import testguard  # noqa: E402

testguard.mark_children()


@pytest.fixture(autouse=True)
def own_radio_lock(tmp_path, monkeypatch):
    monkeypatch.setenv("OPENPMR_RADIO_LOCK", str(tmp_path / "radio.lock"))
    monkeypatch.delenv("OPENPMR_RADIO_LOCK_WAIT", raising=False)
    monkeypatch.setenv("OPENPMR_KEY_DIR", os.path.join(tmp_path, "keydir"))   # lowpower.py's record
    monkeypatch.delenv("LINK_PORT", raising=False)
