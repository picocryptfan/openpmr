"""Every test here gets its own radio lock (tools/radiolock.py), never the real one: a test run
must not wait on the radio, nor hold it while a real run waits."""
import os

import pytest


@pytest.fixture(autouse=True)
def own_radio_lock(tmp_path, monkeypatch):
    monkeypatch.setenv("OPENPMR_RADIO_LOCK", str(tmp_path / "radio.lock"))
    monkeypatch.delenv("OPENPMR_RADIO_LOCK_WAIT", raising=False)
    monkeypatch.setenv("OPENPMR_KEY_DIR", os.path.join(tmp_path, "keydir"))   # lowpower.py's record
    monkeypatch.delenv("LINK_PORT", raising=False)
