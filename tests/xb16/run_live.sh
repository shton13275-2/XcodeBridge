#!/usr/bin/env bash
# Separate from baseline runtime checks. No Apple toolchain/SDK is staged.
set -euo pipefail
repo=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
if [[ $(id -u) == 0 ]]; then
    apt-get install -y lld
    home=/home/xb11ci
    # Reuse the unprivileged user created by the baseline WSL2 run.
    work="$home/xb16-live-source"
    mkdir -p "$work/tests" "$work/scripts"
    cp -r "$repo/tests/"{xb10,xb11,xb16} "$work/tests/"
    cp "$repo/scripts/xb11_swift_probe.py" "$work/scripts/"
    cp "$repo/tests/xb16/run_live.sh" "$work/run_live.sh"
    sed -i 's/\r$//' "$work/tests/xb11/cross/"*.sh "$work/run_live.sh"
    ln -s "$home/fixture" "$work/fixture"
    chown -R xb11ci:xb11ci "$work"
    rc=0
    runuser -u xb11ci -- env HOME="$home" bash "$work/run_live.sh" "$work" "$home/results" || rc=$?
    cp -r "$home/results/." "$out/"
    exit "$rc"
fi
if ! command -v ld64.lld >/dev/null; then
    sudo apt-get install -y lld
fi
envfile=$(mktemp)
trap 'rm -f "$envfile"; timeout 20 /opt/darling/bin/darling shutdown || true' EXIT
# The existing checksum-pinned Linux toolchain is tested on this host, too.
# A missing native dependency is reported as a failed live check.
if ! GITHUB_ENV="$envfile" bash "$repo/tests/xb11/cross/install.sh"; then
    printf '%s\n' '{"status":"failed","error":"pinned Linux Swift installation failed"}' > "$out/xb16-live.json"
    exit 1
fi
source "$envfile"
export XB_SWIFT_BIN
export XB_LLD=$(command -v lld)
export PATH="$XB_SWIFT_BIN:$PATH"
export LC_ALL=C.UTF-8
unset WAYLAND_DISPLAY
xvfb-run -a -s '-screen 0 1024x768x24 -nolisten tcp' \
    python3 "$repo/tests/xb16/live.py" "$repo/fixture" "$out/xb16-live.json"
