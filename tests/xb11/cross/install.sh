#!/usr/bin/env bash
# Use an isolated swift.org Linux release toolchain in this CI job only.
set -euo pipefail
dest=$(mktemp -d)
archive="$dest/swift.tar.gz"
curl --fail --show-error --silent --location --retry 2 --proto '=https' --proto-redir '=https' \
  --connect-timeout 20 --max-time 540 \
  https://download.swift.org/swift-6.3.3-release/ubuntu2404/swift-6.3.3-RELEASE/swift-6.3.3-RELEASE-ubuntu24.04.tar.gz \
  -o "$archive"
echo "da8272a5fddccd65b1529ed0e52e04526e2eadd4237d58d6220efeb973c6cd19  $archive" | sha256sum --check
tar -xzf "$archive" --strip-components=1 -C "$dest"
rm "$archive"
echo "XB_SWIFT_BIN=$dest/usr/bin" >> "$GITHUB_ENV"
