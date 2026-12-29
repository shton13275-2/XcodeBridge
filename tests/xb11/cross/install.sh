#!/usr/bin/env bash
# Use an isolated swift.org Linux release toolchain in this CI job only.
set -euo pipefail
dest=$(mktemp -d)
archive="$dest/swift.tar.gz"
curl --fail --show-error --silent --location --retry 2 --proto '=https' --proto-redir '=https' \
  --connect-timeout 20 --max-time 540 \
  https://download.swift.org/swift-6.2-release/ubuntu2404/swift-6.2-RELEASE/swift-6.2-RELEASE-ubuntu24.04.tar.gz \
  -o "$archive"
echo "8e3d63a3371caad495e694414b9b9a22c5f68c6473077406c7296472a41bc077  $archive" | sha256sum --check
tar -xzf "$archive" --strip-components=1 -C "$dest"
rm "$archive"
echo "XB_SWIFT_BIN=$dest/usr/bin" >> "$GITHUB_ENV"
