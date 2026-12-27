#!/usr/bin/env bash
# Usage: tools/image-has-name.sh IMAGE NAME
# 0 when the firmware image holds the release name NAME (1.0-beta1-test.14) as a text of its own, the one a release's image
# shows at start-up (pmr171_version.h); else says so and ends 1. The test images and a "dev" build show another name.
set -euo pipefail
[ $# -eq 2 ] || { echo "usage: $0 IMAGE NAME" >&2; exit 2; }
python3 -I - "$1" "$2" <<'PY'
import re, sys
name = sys.argv[2]
if not re.fullmatch(r'[0-9]+\.[0-9]+(-(alpha|beta|rc)[0-9]+)?(-test\.[0-9]+)?', name):   # tools/release-version.sh's
    sys.exit("%s is not a release name" % name)
if not re.search(rb'(?<![0-9A-Za-z._+-])' + re.escape(name.encode()) + rb'\0', open(sys.argv[1], 'rb').read()):
    sys.exit("the image doesn't hold the release name %s: not that release's image" % name)
PY
