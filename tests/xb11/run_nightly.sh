#!/usr/bin/env bash
# Start after the existing XB10 installer and controls on the same disposable host.
set -euo pipefail
repo=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
export LC_ALL=C.UTF-8
unset WAYLAND_DISPLAY
(cd "$repo/fixture" && sha256sum -c xb11.sha256)
packages=(xvfb xauth x11-utils fonts-dejavu-core imagemagick)
if [[ $(id -u) == 0 ]]; then
  # WSL2 boots as root. Use a new ordinary user for both X11 and Darling.
  apt-get install -y "${packages[@]}"
  useradd --create-home --user-group --shell /bin/bash xb11ci
  home=/home/xb11ci
  mkdir -p "$home/tests/xb11" "$home/scripts" "$home/results"
  cp "$repo/tests/xb11/"*.swift "$repo/tests/xb11/run_nightly.py" "$home/tests/xb11/"
  cp "$repo/scripts/xb11_swift_probe.py" "$home/scripts/"
  cp -r "$repo/fixture" "$home/"
  chown -R xb11ci:xb11ci "$home"/{results,tests,scripts,fixture}
  install -m 600 -o xb11ci -g xb11ci /dev/null "$home/.Xauthority"
  cd "$home"
  rc=0
  runuser -u xb11ci -- env HOME="$home" XAUTHLOCALHOSTNAME="$(hostname)" \
    xvfb-run -a -f "$home/.Xauthority" -s '-screen 0 1024x768x24 -nolisten tcp' \
    python3 "$home/tests/xb11/run_nightly.py" "$home/fixture" "$home/results" || rc=$?
  cp -r "$home/results/." "$out/"
  exit "$rc"
fi
sudo apt-get install -y "${packages[@]}"
xvfb-run -a -s '-screen 0 1024x768x24 -nolisten tcp' \
  python3 "$repo/tests/xb11/run_nightly.py" "$repo/fixture" "$out"
