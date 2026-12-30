#!/usr/bin/env bash
# Use an isolated swift.org Linux release toolchain in this CI job only.
set -euo pipefail
dest=$(mktemp -d)
archive="$dest/swift.tar.gz"
trap 'rm -rf "$dest"' ERR
curl --fail --show-error --silent --location --retry 2 --proto '=https' --proto-redir '=https' \
  --connect-timeout 20 --max-time 540 \
  https://download.swift.org/swift-6.3.3-release/ubuntu2404/swift-6.3.3-RELEASE/swift-6.3.3-RELEASE-ubuntu24.04.tar.gz \
  -o "$archive"
echo "da8272a5fddccd65b1529ed0e52e04526e2eadd4237d58d6220efeb973c6cd19  $archive" | sha256sum --check
exclude=()
if [[ ${XB_SWIFT_COMPACT:-0} == 1 ]]; then
  # Only live Swift source completion and compile-basic.sh use this install.
  # Keep frontend/driver, SourceKit, clang resources, dynamic Swift runtime,
  # and objdump. Omit unrelated debugger, static SDK and package-build tools.
  exclude=(--exclude='*/usr/lib/swift_static' --exclude='*/usr/lib/liblldb*'
           --exclude='*/usr/bin/lldb*' --exclude='*/usr/lib/python*/site-packages/lldb*'
           --exclude='*/usr/bin/swift-build*' --exclude='*/usr/bin/swift-package*'
           --exclude='*/usr/bin/swift-test*' --exclude='*/usr/bin/swift-run*'
           --exclude='*/usr/bin/clangd' --exclude='*/usr/share/pm')
fi
tar "${exclude[@]}" -xzf "$archive" --strip-components=1 -C "$dest"
rm "$archive"
echo "XB_SWIFT_BIN=$dest/usr/bin" >> "$GITHUB_ENV"
