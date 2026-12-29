#!/usr/bin/env bash
# Experimental host compiler adapter; not a guest swiftc replacement.
set -euo pipefail
if [[ $# != 2 ]]; then
  echo "usage: bash compile-basic.sh SOURCE.swift OUTPUT" >&2
  exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
bin=${XB_SWIFT_BIN:?set XB_SWIFT_BIN to pinned Linux Swift usr/bin}
src=$(realpath -- "$1")
out=$(realpath -m -- "$2")
test -f "$src"
test "$src" != "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
python3 "$here/interfaces.py" "$tmp/modules"
"$bin/swiftc" -target x86_64-apple-macosx13 -O -wmo -I "$tmp/modules" \
  -module-cache-path "$tmp/cache" -Xfrontend -disable-all-autolinking \
  -c "$src" -o "$tmp/main.o"
"${XB_LLD:-/usr/bin/lld-18}" -flavor darwin -arch x86_64 \
  -platform_version macos 13.0 13.0 -e _main -L"$here/../../xb10" \
  -lSystem "$tmp/main.o" "$here/libswiftCore.tbd" -o "$tmp/program"
"$bin/llvm-objdump" --macho --dylibs-used "$tmp/program"
install -m 755 -- "$tmp/program" "$out"
