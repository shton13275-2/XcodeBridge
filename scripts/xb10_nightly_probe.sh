#!/usr/bin/env bash
# Run only on a disposable Ubuntu 26.04 x86_64 CI host, not a user's existing installation.
set -euo pipefail
repo=$(cd "$1" && pwd)
results=$(mkdir -p "$2" && cd "$2" && pwd)
exec > >(tee "$results/install.log") 2>&1
. /etc/os-release
test "$ID" = ubuntu && test "$VERSION_ID" = 26.04
test "$(uname -m)" = x86_64
if [[ "${XCODEBRIDGE_REQUIRE_WSL2:-0}" = 1 ]]; then
  grep -qi 'microsoft.*wsl2\|wsl2.*microsoft' /proc/sys/kernel/osrelease
fi
uname -a
df -h /
test ! -e /opt/darling
as_root() { if [[ $(id -u) == 0 ]]; then "$@"; else sudo "$@"; fi; }
export DEBIAN_FRONTEND=noninteractive
as_root apt-get update
as_root apt-get install -y curl python3 xz-utils libegl1 libgl1 libopengl0 libgles1 libgles2 libglu1-mesa \
  ocl-icd-libopencl1 libvulkan1 libgbm1 libx11-6 libxcursor1 libxext6 libxi6 libxrandr2 \
  libxkbfile1 libxkbcommon0 libwayland-client0 libwayland-cursor0 libwayland-egl1 \
  libcairo2 libfontconfig1 libfreetype6 libpng16-16t64 libjpeg-turbo8 libgif7 libtiff6 \
  libdbus-1-3 libpulse0 libfuse2t64 libllvm21 libavcodec62 libavformat62 libavutil60 \
  libswresample6 libswscale9
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
python3 "$repo/scripts/xb10_nightly.py" --lock "$repo/config/darling-nightly.json" --destination "$tmp" | tee "$results/nightly-verification.json"
# No proprietary Apple application, SDK, or dyld cache is downloaded or staged.
# Archives are pinned, verified in full and installed only on a fresh disposable runner.
for kind in macho host-x86_64; do
  archive=$(python3 -c 'import json,sys; x=json.load(open(sys.argv[1])); print("darling-"+x["date"]+"-"+x["commit"]+"-"+sys.argv[2]+".tar.xz")' "$repo/config/darling-nightly.json" "$kind")
  as_root tar -xJf "$tmp/$archive" -C /
done
darling=/opt/darling/bin/darling
test -x "$darling"
if [[ "${XCODEBRIDGE_INSTALL_ONLY:-0}" = 1 ]]; then
  test -d /opt/darling/libexec/darling
  echo "Verified Darling installation; runtime probes intentionally not requested."
  exit 0
fi
# Use independent invocations, preserve all results even if a fixture fails.
status=0
for fixture in cli foundation; do
  if ! python3 "$repo/scripts/probe_darling.py" --darling "$darling" --macho "$repo/fixture/$fixture" | tee "$results/$fixture.json"; then
    status=1
  fi
done
python3 - <<'PY' | tee "$results/framework-inventory.json"
import json
from pathlib import Path
root = Path("/opt/darling/libexec/darling")
paths = ["usr/lib/swift/libswiftCore.dylib", "System/Library/Frameworks/Foundation.framework", "System/Library/Frameworks/AppKit.framework", "System/Library/Frameworks/SwiftUI.framework"]
print(json.dumps({"status": "presence_only", "paths": {p: (root / p).exists() for p in paths}}, indent=2))
PY
{ ls -l /dev/fuse || true; ps -eo pid,ppid,stat,etime,args | grep -E '[d]arling|[m]ldr|[v]chroot' || true; } > "$results/host-diagnostics.txt" 2>&1
if [[ -f "$HOME/.darling/private/var/log/dserver.log" ]]; then cp "$HOME/.darling/private/var/log/dserver.log" "$results/dserver.log"; fi
if [[ "${XCODEBRIDGE_XB11_SWIFT:-0}" = 1 ]]; then
  if ! python3 "$repo/scripts/xb11_swift_probe.py" --darling "$darling" --sources "$repo/tests/xb11" --output "$results/swift-observation.json"; then
    status=1
  fi
fi
timeout 20 "$darling" shutdown || true
exit "$status"
