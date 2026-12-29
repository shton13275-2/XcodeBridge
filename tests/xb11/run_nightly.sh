#!/usr/bin/env bash
# Start after the existing XB10 installer and controls on the same disposable host.
set -euo pipefail
repo=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
export LC_ALL=C.UTF-8
unset WAYLAND_DISPLAY
(cd "$repo/fixture" && sha256sum -c xb11.sha256)
if [[ $(id -u) == 0 ]]; then
  apt-get install -y xvfb xauth x11-utils fonts-dejavu-core
else
  sudo apt-get install -y xvfb xauth x11-utils fonts-dejavu-core
fi
xvfb-run -a -s '-screen 0 1024x768x24 -nolisten tcp' \
  python3 "$repo/tests/xb11/run_nightly.py" "$repo/fixture" "$out"
