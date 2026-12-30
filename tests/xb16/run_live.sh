#!/usr/bin/env bash
# Separate from baseline runtime checks. No Apple toolchain/SDK is staged.
set -euo pipefail
repo=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
if [[ $(id -u) == 0 ]]; then
    apt-get install -y lld libncurses6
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
    runuser -u xb11ci -- env HOME="$home" XB_SWIFT_COMPACT=1 bash "$work/run_live.sh" "$work" "$home/results" || rc=$?
    cp -r "$home/results/." "$out/"
    exit "$rc"
fi
if ! command -v ld64.lld >/dev/null; then
    sudo apt-get install -y lld
fi
df -h /
envfile=$(mktemp)
compat=$(mktemp -d)
trap 'if [[ ! -f "$out/xb16-live.json" ]]; then printf "%s\n" "{\"status\":\"failed\",\"error\":\"host tooling setup failed; see job log\"}" > "$out/xb16-live.json"; fi' ERR
trap 'rm -f "$envfile"; rm -rf "$compat"; timeout 20 /opt/darling/bin/darling shutdown || true' EXIT
# The existing checksum-pinned Linux toolchain is tested on this host, too.
# A missing native dependency is reported as a failed live check.
if ! GITHUB_ENV="$envfile" bash "$repo/tests/xb11/cross/install.sh"; then
    printf '%s\n' '{"status":"failed","error":"pinned Linux Swift installation failed"}' > "$out/xb16-live.json"
    exit 1
fi
source "$envfile"
export XB_SWIFT_BIN
# Noble Swift requires the old libxml2 SONAME. Use Ubuntu's signed Noble
# package indexes in isolated APT state, and extract only into this temp dir.
# Never downgrade host packages or create a fake SONAME symlink.
mkdir -p "$compat/lists/partial" "$compat/debs" "$compat/root" "$compat/cache/archives/partial"
printf '%s\n'     'deb [signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] https://archive.ubuntu.com/ubuntu noble main'     'deb [signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] https://archive.ubuntu.com/ubuntu noble-updates main'     'deb [signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] https://security.ubuntu.com/ubuntu noble-security main'     > "$compat/noble.list"
apt_opts=(-o "Dir::Etc::sourcelist=$compat/noble.list" -o Dir::Etc::sourceparts=-     -o "Dir::State::lists=$compat/lists" -o Dir::State::status=/dev/null     -o "Dir::Cache=$compat/cache" -o APT::Get::List-Cleanup=0)
apt-get "${apt_opts[@]}" update
(cd "$compat/debs" && apt-get "${apt_opts[@]}" download libxml2 libicu74)
for package in "$compat/debs/"*.deb; do
    dpkg-deb -f "$package" Package Version Architecture
    dpkg-deb -x "$package" "$compat/root"
done
export XB16_SWIFT_LIBS="$compat/root/usr/lib/x86_64-linux-gnu"
for tool in sourcekit-lsp swift-frontend swiftc; do
    LD_LIBRARY_PATH="$XB16_SWIFT_LIBS" ldd "$XB_SWIFT_BIN/$tool"
done
LD_LIBRARY_PATH="$XB16_SWIFT_LIBS" "$XB_SWIFT_BIN/sourcekit-lsp" --help >/dev/null
export XB_LLD=$(command -v lld)
export PATH="$XB_SWIFT_BIN:$PATH"
export LC_ALL=C.UTF-8
export XAUTHLOCALHOSTNAME="$(hostname)"
unset WAYLAND_DISPLAY
xvfb-run -a -s '-screen 0 1024x768x24 -nolisten tcp' \
    python3 "$repo/tests/xb16/live.py" "$repo/fixture" "$out/xb16-live.json"
