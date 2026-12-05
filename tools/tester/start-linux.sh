#!/usr/bin/env bash
# Starts the OpenPMR app from the folder next to this script (or the folder given as the first argument).
# Serves it on 127.0.0.1 only, on a free port, and opens it in an app window of Chromium, Chrome or Edge,
# whichever is installed; if none is, it prints the address. Ctrl+C or closing the window's terminal stops it.
# With OPENPMR_NO_BROWSER=1 it opens nothing (for tests). Needs python3.
set -u
here=$(cd "$(dirname "$0")" && pwd -P)
dir=${1:-$here/app}
[ -f "$dir/index.html" ] || dir=$here
[ -f "$dir/index.html" ] || { echo "index.html not found in $dir" >&2; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 is needed to serve the app" >&2; exit 2; }
# Cable updates reach the radio's updater (USB id 0483:df11) only with a udev rule. If it is missing, offer to
# install it once through a password window (pkexec); Cancel skips it and prints the command instead.
rule=50-openpmr-dfu.rules
if [ "${OPENPMR_NO_BROWSER:-}" != 1 ] && [ -f "$here/$rule" ] && ! cmp -s "$here/$rule" "/etc/udev/rules.d/$rule"; then
  echo "Cable updates need a one-time system rule. A password window opens; Cancel skips it (the USB stick needs none)."
  if ! command -v pkexec >/dev/null 2>&1 || ! pkexec sh -c 'install -m 0644 "$1" /etc/udev/rules.d/ && udevadm control --reload-rules' sh "$here/$rule"; then
    echo "Not installed. To install it later: sudo cp \"$here/$rule\" /etc/udev/rules.d/ && sudo udevadm control --reload-rules"
  fi
fi
port=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1]); s.close()')
url="http://127.0.0.1:$port/"
python3 -m http.server "$port" --bind 127.0.0.1 --directory "$dir" >/dev/null 2>&1 &
srv=$!
trap 'kill "$srv" 2>/dev/null; wait "$srv" 2>/dev/null' EXIT
trap 'exit 130' INT TERM HUP
for _ in $(seq 1 50); do
  python3 -c "import socket,sys; s=socket.socket(); s.settimeout(0.2); sys.exit(s.connect_ex(('127.0.0.1',$port)))" && break
  sleep 0.1
done
echo "OpenPMR is at $url (this window keeps it running; press Ctrl+C to stop)"
browser=
if [ "${OPENPMR_NO_BROWSER:-}" != 1 ]; then
  for b in chromium chromium-browser google-chrome google-chrome-stable chrome microsoft-edge microsoft-edge-stable; do
    command -v "$b" >/dev/null 2>&1 && { browser=$b; break; }
  done
  if [ -n "$browser" ]; then
    # A profile folder of its own keeps this window from joining an open browser, so the script waits for it to
    # close. It stays between launches: it holds the radio's USB permissions and the backups kept in the browser.
    prof="${XDG_DATA_HOME:-$HOME/.local/share}/OpenPMR/browser"
    mkdir -p -- "$prof"
    "$browser" --app="$url" --user-data-dir="$prof" --no-first-run >/dev/null 2>&1
    exit 0
  fi
  echo "No Chromium, Chrome or Edge found. Open $url in one of them."
fi
wait "$srv"
