#!/usr/bin/env bash
# Build only the project probes. Keep native Linux executables and IR out of the artifact.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=$(mkdir -p "$1" && cd "$1" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
bin=${XB_SWIFT_BIN:?set XB_SWIFT_BIN to the Swift 6.2 Linux usr/bin directory}
# Ubuntu 24.04 does not guarantee an unversioned ld64.lld alias.
ld64=("${XB_LLD:-/usr/bin/lld-18}" -flavor darwin)
"$bin/swiftc" --version
"${ld64[@]}" --version
for name in basic foundation; do
  "$bin/swiftc" "$here/../$name.swift" -o "$tmp/$name.elf"
  expected=XCODEBRIDGE_XB11_SWIFT_OK
  if [[ $name == foundation ]]; then expected=XCODEBRIDGE_XB11_FOUNDATION_OK; fi
  result=$("$tmp/$name.elf")
  test "$result" = "$expected"
  echo "Linux control $name: $result"
done
cflags=(-target x86_64-apple-macosx11 -ffreestanding -fno-stack-protector -Wall -Wextra -Werror)
ldflags=(-arch x86_64 -platform_version macos 11.0 11.0 -e _main -L"$here/../../xb10" -lSystem)
"$bin/clang" "${cflags[@]}" -c "$here/bridge.c" -o "$tmp/bridge-c.o"
for name in basic characters bridge; do
  src="$here/$name.swift"
  swiftflags=()
  link=("$here/libswiftCore.tbd")
  case "$name" in
    basic) src="$here/../basic.swift" ;;
    characters) link+=("$here/libswiftFoundation.tbd") ;;
    bridge) swiftflags=(-import-objc-header "$here/bridge.h"); link+=("$tmp/bridge-c.o") ;;
  esac
  "$bin/swiftc" -O -wmo -Xfrontend -disable-all-autolinking -emit-ir "${swiftflags[@]}" "$src" -o "$tmp/$name.ll"
  python3 "$here/convert_ir.py" "$tmp/$name.ll" "$tmp/$name.darwin.ll"
  "$bin/clang" -target x86_64-apple-macosx11 -O2 -x ir -c "$tmp/$name.darwin.ll" -o "$tmp/$name.o"
  exe="$out/swift-$name"
  "${ld64[@]}" "${ldflags[@]}" "$tmp/$name.o" "${link[@]}" -o "$exe"
  "$bin/llvm-objdump" --macho --dylibs-used --bind --lazy-bind "$exe" | tee "$tmp/$name.bind"
  grep -q '/usr/lib/swift/libswiftCore.dylib' "$tmp/$name.bind"
  if [[ $name == characters ]]; then
    grep -Fq '_$s10Foundation12CharacterSetV13decimalDigitsACvgZ' "$tmp/$name.bind"
    grep -Fq '_$s10Foundation12CharacterSetV8containsySbs7UnicodeO6ScalarVF' "$tmp/$name.bind"
  fi
done
"$bin/clang" "${cflags[@]}" -I"$here" -c "$here/../../xb12/window.c" -o "$tmp/window.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/window.o" -o "$out/window"
(cd "$out" && sha256sum swift-* window > xb11.sha256)
