#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
out=$(mkdir -p "$1" && cd "$1" && pwd)
for target in cli foundation; do
  clang -target x86_64-apple-macos11 -ffreestanding -fno-stack-protector -Wall -Wextra -Werror -c "$root/$target.c" -o "$out/$target.o"
  ld64.lld -arch x86_64 -platform_version macos 11.0 11.0 -e _main -L"$root" -lSystem -o "$out/$target" "$out/$target.o"
  rm "$out/$target.o"
done
