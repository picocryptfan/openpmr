"""Every process a test here starts is marked as a test's (tools/testguard.py), on every system."""

import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import testguard  # noqa: E402

testguard.mark_children()
