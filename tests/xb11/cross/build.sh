#!/usr/bin/env bash
# Build only the project probes. Keep native Linux executables and module files out of the artifact.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=$(mkdir -p "$1" && cd "$1" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
bin=${XB_SWIFT_BIN:?set XB_SWIFT_BIN to the Swift 6.3.3 Linux usr/bin directory}
export PATH="$bin:$PATH"
# Ubuntu 24.04 does not guarantee an unversioned ld64.lld alias.
ld64=("${XB_LLD:-/usr/bin/lld-18}" -flavor darwin)
"$bin/swiftc" --version
"${ld64[@]}" --version
# XB15: validate the host development tools separately from guest execution.
python3 - "$bin" "$out/xb15-host-tools.json" <<'PY'
import json, pathlib, subprocess, sys
root = pathlib.Path(sys.argv[1])
report = {}
for name in ("swiftc", "swift-frontend", "lldb", "sourcekit-lsp"):
    executable = root / name
    if not executable.is_file():
        report[name] = {"status": "missing"}
        continue
    try:
        option = "--help" if name == "sourcekit-lsp" else "--version"
        result = subprocess.run([str(executable), option], capture_output=True,
                                text=True, errors="replace", timeout=30)
        report[name] = {"status": ("help_ok" if option == "--help" else "version_ok") if result.returncode == 0 else "probe_failed",
                        "option": option,
                        "exit_code": result.returncode, "stdout": result.stdout,
                        "stderr": result.stderr}
    except (OSError, subprocess.TimeoutExpired) as error:
        report[name] = {"status": "launch_failed", "error": str(error)}
pathlib.Path(sys.argv[2]).write_text(json.dumps(report, indent=2) + "\n")
print(json.dumps(report, indent=2))
PY
python3 "$here/xb15_lsp.py" "$bin/sourcekit-lsp" "$out/xb15-lsp.json"
python3 "$here/interfaces.py" "$tmp/modules"
mkdir -p "$tmp/modules/Foundation.swiftmodule"
cp "$here/Foundation.swiftinterface" "$tmp/modules/Foundation.swiftmodule/x86_64-apple-macos.swiftinterface"
for name in basic foundation; do
  "$bin/swiftc" "$here/../$name.swift" -o "$tmp/$name.elf"
  expected=XCODEBRIDGE_XB11_SWIFT_OK
  if [[ $name == foundation ]]; then expected=XCODEBRIDGE_XB11_FOUNDATION_OK; fi
  result=$("$tmp/$name.elf")
  test "$result" = "$expected"
  echo "Linux control $name: $result"
done
cflags=(-target x86_64-apple-macosx13 -ffreestanding -fno-stack-protector -Wall -Wextra -Werror)
ldflags=(-arch x86_64 -platform_version macos 13.0 13.0 -e _main -L"$here/../../xb10" -lSystem)
"$bin/clang" "${cflags[@]}" -c "$here/bridge.c" -o "$tmp/bridge-c.o"
for name in basic characters bridge xb15; do
  src="$here/$name.swift"
  swiftflags=()
  link=("$here/libswiftCore.tbd")
  case "$name" in
    basic|xb15) src="$here/../$name.swift" ;;
    characters) link+=("$here/libswiftFoundation.tbd") ;;
    bridge) swiftflags=(-import-objc-header "$here/bridge.h"); link+=("$tmp/bridge-c.o") ;;
  esac
  "$bin/swiftc" -target x86_64-apple-macosx13 -O -wmo -I "$tmp/modules" \
    -module-cache-path "$tmp/cache" -Xfrontend -disable-all-autolinking \
    "${swiftflags[@]}" -c "$src" -o "$tmp/$name.o"
  exe="$out/swift-$name"
  "${ld64[@]}" "${ldflags[@]}" "$tmp/$name.o" "${link[@]}" -o "$exe"
  "$bin/llvm-objdump" --macho --dylibs-used --dyld-info "$exe" | tee "$tmp/$name.bind"
  grep -q '/usr/lib/swift/libswiftCore.dylib' "$tmp/$name.bind"
  if [[ $name == characters ]]; then
    # Inspect undefined imports independently of the dyld fixup encoding.
    "$bin/llvm-nm" --undefined-only --format=darwin "$exe" | tee "$tmp/$name.imports"
    grep -Fq '_$s10Foundation12CharacterSetVMa' "$tmp/$name.imports"
    grep -Fq '_$s10Foundation12CharacterSetV13decimalDigitsACvgZ' "$tmp/$name.imports"
    grep -Fq '_$s10Foundation12CharacterSetV8containsySbs7UnicodeO6ScalarVF' "$tmp/$name.imports"
  fi
done
# Only the Darwin executable leaves the build machine. Keep the ELF and DWARF local.
"$bin/swiftc" -g -Onone "$here/../xb15.swift" -o "$tmp/xb15.elf"
python3 "$here/xb15_lldb.py" "$bin/lldb" "$tmp/xb15.elf" "$out/swift-xb15" "$out/xb15-lldb.json"
bash "$here/compile-basic.sh" "$here/../basic.swift" "$tmp/adapter-basic"
# Execute the adapter-produced binary in the existing guest fixture gate.
cp "$tmp/adapter-basic" "$out/swift-basic"
"$bin/clang" "${cflags[@]}" -I"$here" -c "$here/../../xb12/window.c" -o "$tmp/window.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/window.o" -o "$out/window"
# Independent loader probes; a failed framework must not mask the others.
for name in Combine SwiftUI SwiftUICore AttributeGraph Metal WebKit; do
  location=Frameworks
  if [[ $name == AttributeGraph ]]; then location=PrivateFrameworks; fi
  cat > "$tmp/load.c" <<EOF
extern void *dlopen(const char *, int);
extern int puts(const char *);
int main(void) {
    if (!dlopen("/System/Library/$location/$name.framework/$name", 2)) return 1;
    puts("XB13_LOAD_OK");
    return 0;
}
EOF
  "$bin/clang" "${cflags[@]}" -c "$tmp/load.c" -o "$tmp/load.o"
  "${ld64[@]}" "${ldflags[@]}" "$tmp/load.o" -o "$out/load-$name"
done
# Test a real public Metal API, independently of successful framework loading.
cat > "$tmp/metal.c" <<'EOF'
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int puts(const char *);
int main(void) {
    void *library = dlopen("/System/Library/Frameworks/Metal.framework/Metal", 2);
    if (!library) return 1;
    void *(*create)(void) = (void *(*)(void))dlsym(library, "MTLCreateSystemDefaultDevice");
    if (!create) return 2;
    if (!create()) return 3;
    puts("XB14_METAL_DEVICE_OK");
    return 0;
}
EOF
"$bin/clang" "${cflags[@]}" -c "$tmp/metal.c" -o "$tmp/metal.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/metal.o" -o "$out/metal-device"
cat > "$tmp/webkit.c" <<'EOF'
#include "objc.h"
int main(void) {
    if (!load_runtime("/System/Library/Frameworks/WebKit.framework/WebKit")) return 1;
    if (!cls("WKWebView") || !cls("WKWebViewConfiguration")) return 2;
    Object pool = get(cls("NSAutoreleasePool"), "new");
    if (!pool) return 3;
    Object config = get(cls("WKWebViewConfiguration"), "new");
    if (!config) return 4;
    Object preferences = get(config, "preferences");
    if (!preferences || !equal(string("XB14"), string("XB14"))) return 5;
    puts("XB14_WEBKIT_CONFIG_OK");
    return 0;
}
EOF
"$bin/clang" "${cflags[@]}" -I"$here" -c "$tmp/webkit.c" -o "$tmp/webkit.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/webkit.o" -o "$out/webkit-config"
cat > "$tmp/metal-buffer.c" <<'EOF'
#include "objc.h"
int main(void) {
    if (!load_runtime("/System/Library/Frameworks/Metal.framework/Metal")) return 1;
    void *lib = dlopen("/System/Library/Frameworks/Metal.framework/Metal", 2);
    Object (*create)(void) = (Object (*)(void))dlsym(lib, "MTLCreateSystemDefaultDevice");
    if (!create) return 2;
    Object device = create();
    if (!device) return 3;
    Object buffer = ((Object (*)(Object, Object, Word, Word))send)(
        device, sel("newBufferWithLength:options:"), 4096, 0);
    if (!buffer) return 4;
    if (((Word (*)(Object, Object))send)(buffer, sel("length")) != 4096) return 5;
    volatile unsigned char *bytes = get(buffer, "contents");
    if (!bytes) return 6;
    for (Word i = 0; i < 4096; ++i) bytes[i] = (unsigned char)(i ^ 0x5a);
    for (Word i = 0; i < 4096; ++i)
        if (bytes[i] != (unsigned char)(i ^ 0x5a)) return 7;
    puts("XB14_METAL_BUFFER_OK");
    return 0;
}
EOF
"$bin/clang" "${cflags[@]}" -I"$here" -c "$tmp/metal-buffer.c" -o "$tmp/metal-buffer.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/metal-buffer.o" -o "$out/metal-buffer"
# XB16-4: test actual CALayer state and hierarchy, not just dlopen.
cat > "$tmp/quartz-layer.c" <<'EOF'
#include "objc.h"
int main(void) {
    if (!load_runtime("/System/Library/Frameworks/QuartzCore.framework/QuartzCore")) return 1;
    Object pool = get(cls("NSAutoreleasePool"), "new");
    if (!pool || !cls("CALayer")) return 2;
    Object parent = get(cls("CALayer"), "layer");
    Object child = get(cls("CALayer"), "layer");
    if (!parent || !child) return 3;
    ((void (*)(Object, Object, Object))send)(parent, sel("addSublayer:"), child);
    if (get(child, "superlayer") != parent) return 4;
    ((void (*)(Object, Object, float))send)(child, sel("setOpacity:"), 0.5f);
    if (((float (*)(Object, Object))send)(child, sel("opacity")) != 0.5f) return 5;
    get(child, "removeFromSuperlayer");
    if (get(child, "superlayer")) return 6;
    puts("XB16_QUARTZ_LAYER_OK");
    return 0;
}
EOF
"$bin/clang" "${cflags[@]}" -I"$here" -c "$tmp/quartz-layer.c" -o "$tmp/quartz-layer.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/quartz-layer.o" -o "$out/quartz-layer"
# XB16-4: exercise CPU bitmap rendering with explicit RGBA byte order.
cat > "$tmp/cg-bitmap.c" <<'EOF'
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int puts(const char *);
typedef unsigned long Size;
typedef struct { double x, y, width, height; } Rect;
int main(void) {
    void *lib = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics", 2);
    if (!lib) return 1;
    void *(*space)(void) = (void *(*)(void))dlsym(lib, "CGColorSpaceCreateDeviceRGB");
    void *(*create)(void *, Size, Size, Size, Size, void *, unsigned int) =
        (void *(*)(void *, Size, Size, Size, Size, void *, unsigned int))dlsym(lib, "CGBitmapContextCreate");
    void (*color)(void *, double, double, double, double) =
        (void (*)(void *, double, double, double, double))dlsym(lib, "CGContextSetRGBFillColor");
    void (*fill)(void *, Rect) = (void (*)(void *, Rect))dlsym(lib, "CGContextFillRect");
    void (*release)(void *) = (void (*)(void *))dlsym(lib, "CGContextRelease");
    void (*release_space)(void *) = (void (*)(void *))dlsym(lib, "CGColorSpaceRelease");
    if (!space || !create || !color || !fill || !release || !release_space) return 2;
    unsigned char pixels[64];
    volatile unsigned char *initial = pixels;
    for (Size i = 0; i < sizeof pixels; ++i) initial[i] = 0;
    void *rgb = space();
    if (!rgb) return 3;
    void *ctx = create(pixels, 4, 4, 8, 16, rgb, 0x4001);
    if (!ctx) { release_space(rgb); return 4; }
    color(ctx, 1, 0, 0, 1);
    fill(ctx, (Rect){0, 0, 4, 4});
    release(ctx);
    release_space(rgb);
    for (Size i = 0; i < sizeof pixels; i += 4)
        if (pixels[i] != 255 || pixels[i+1] || pixels[i+2] || pixels[i+3] != 255) return 5;
    puts("XB16_CG_BITMAP_OK");
    return 0;
}
EOF
"$bin/clang" "${cflags[@]}" -c "$tmp/cg-bitmap.c" -o "$tmp/cg-bitmap.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/cg-bitmap.o" -o "$out/cg-bitmap"
# XB16-4: inspect SwiftUI exported entry points without guessing Swift ABI calls.
cat > "$tmp/swiftui-symbol.c" <<'EOF'
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int puts(const char *);
int main(void) {
    void *lib = dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", 2);
    if (!lib) return 1;
    if (!dlsym(lib, "$s7SwiftUI4TextVMa")) return 2;
    puts("XB16_SWIFTUI_TEXT_SYMBOL_OK");
    return 0;
}
EOF
"$bin/clang" "${cflags[@]}" -c "$tmp/swiftui-symbol.c" -o "$tmp/swiftui-symbol.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/swiftui-symbol.o" -o "$out/swiftui-symbol"
# Invoke the Swift metadata accessor using the compiler's Swift calling convention.
cat > "$tmp/swiftui-metadata.c" <<'EOF'
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int puts(const char *);
typedef struct { const void *metadata; unsigned long state; } MetadataResponse;
typedef MetadataResponse (__attribute__((swiftcall)) *Accessor)(unsigned long);
int main(void) {
    void *lib = dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", 2);
    if (!lib) return 1;
    Accessor accessor = (Accessor)dlsym(lib, "$s7SwiftUI4TextVMa");
    if (!accessor) return 2;
    MetadataResponse first = accessor(0);
    MetadataResponse second = accessor(0);
    if (!first.metadata || first.metadata != second.metadata) return 3;
    if (first.state != 0 || second.state != 0) return 4;
    puts("XB16_SWIFTUI_METADATA_OK");
    return 0;
}
EOF
"$bin/clang" "${cflags[@]}" -c "$tmp/swiftui-metadata.c" -o "$tmp/swiftui-metadata.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/swiftui-metadata.o" -o "$out/swiftui-metadata"
# Inspect Text value-witness layout before attempting construction.
cat > "$tmp/swiftui-layout.c" <<'EOF'
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int puts(const char *);
typedef struct { const void *metadata; unsigned long state; } Response;
typedef Response (__attribute__((swiftcall)) *Accessor)(unsigned long);
typedef struct {
    void *functions[8];
    unsigned long size, stride;
    unsigned int flags, extra_inhabitants;
} Witnesses;
int main(void) {
    void *lib = dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", 2);
    if (!lib) return 1;
    Accessor accessor = (Accessor)dlsym(lib, "$s7SwiftUI4TextVMa");
    if (!accessor) return 2;
    Response response = accessor(0);
    if (!response.metadata || response.state) return 3;
    const Witnesses *w = ((const Witnesses *const *)response.metadata)[-1];
    if (!w || !w->size || w->stride < w->size || w->stride > 4096) return 4;
    unsigned long alignment = (w->flags & 255u) + 1u;
    if ((alignment & (alignment - 1)) || w->stride % alignment) return 5;
    if (!w->functions[1] || !w->functions[2]) return 6;
    puts("XB16_SWIFTUI_LAYOUT_OK");
    return 0;
}
EOF
"$bin/clang" "${cflags[@]}" -c "$tmp/swiftui-layout.c" -o "$tmp/swiftui-layout.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/swiftui-layout.o" -o "$out/swiftui-layout"
# Compile a declaration-only SwiftUI client; do not fabricate a runtime implementation.
mkdir -p "$tmp/modules/SwiftUI.swiftmodule"
cat > "$tmp/modules/SwiftUI.swiftmodule/x86_64-apple-macos.swiftinterface" <<'EOF'
// swift-interface-format-version: 1.0
// swift-compiler-version: Swift version 6.3.3 (swift-6.3.3-RELEASE)
// swift-module-flags: -target x86_64-apple-macosx13.0 -enable-library-evolution -swift-version 5 -module-name SwiftUI
import Swift
public struct Text {
    public init<S>(_ content: S) where S : Swift.StringProtocol
}
EOF
cat > "$tmp/text-client.swift" <<'EOF'
import SwiftUI
public func makeText(_ value: String) -> Text { Text(value) }
EOF
"$bin/swiftc" -target x86_64-apple-macosx13 -I "$tmp/modules" \
  -module-cache-path "$tmp/cache" -Xfrontend -disable-all-autolinking \
  -c "$tmp/text-client.swift" -o "$tmp/text-client.o"
"$bin/llvm-nm" --undefined-only --format=darwin "$tmp/text-client.o" | tee "$out/xb16-swiftui-client-imports.txt"
grep -Fq 'SwiftUI4TextV' "$out/xb16-swiftui-client-imports.txt"
# Resolve the exact initializer import emitted by the Swift compiler.
cat > "$tmp/swiftui-init-symbol.c" <<'EOF'
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int puts(const char *);
int main(void) {
    void *lib = dlopen("/System/Library/Frameworks/SwiftUI.framework/SwiftUI", 2);
    if (!lib) return 1;
    if (!dlsym(lib, "$s7SwiftUI4TextVyACxcSyRzlufC")) return 2;
    puts("XB16_SWIFTUI_INIT_SYMBOL_OK");
    return 0;
}
EOF
"$bin/clang" "${cflags[@]}" -c "$tmp/swiftui-init-symbol.c" -o "$tmp/swiftui-init-symbol.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/swiftui-init-symbol.o" -o "$out/swiftui-init-symbol"
# Construct and destroy a real Text value using compiler-generated Swift ABI calls.
cat > "$tmp/text-run.swift" <<'EOF'
import SwiftUI
@_silgen_name("xb16_text_stage") func stage(_ number: Int32)
@inline(never) func exercise(_ value: String) {
    stage(2)
    let text = Text(value)
    stage(3)
    withExtendedLifetime(text) { stage(4) }
}
stage(1)
exercise("XcodeBridge")
stage(5)
EOF
"$bin/swiftc" -target x86_64-apple-macosx13 -O -wmo -I "$tmp/modules" \
  -module-cache-path "$tmp/cache" -Xfrontend -disable-all-autolinking \
  -c "$tmp/text-run.swift" -o "$tmp/text-run.o"
# Derive imports from the actual object. Only Text imports are assigned to SwiftUI;
# Swift runtime imports are assigned to libswiftCore. No implementations are supplied.
"$bin/llvm-nm" --undefined-only --format=darwin "$tmp/text-run.o" | tee "$out/xb16-text-run-imports.txt"
python3 - "$out/xb16-text-run-imports.txt" "$tmp" <<'PY'
import pathlib, sys, json
source, root = map(pathlib.Path, sys.argv[1:])
symbols = [line.split()[-1] for line in source.read_text().splitlines() if "(undefined)" in line]
groups = {"SwiftUI": [], "swiftCore": []}
for symbol in symbols:
    if symbol.startswith("_$s7SwiftUI"):
        groups["SwiftUI"].append(symbol)
    elif symbol.startswith(("_$s", "_swift_")):
        groups["swiftCore"].append(symbol)
assert "_$s7SwiftUI4TextVyACxcSyRzlufC" in groups["SwiftUI"], symbols
for name, path in [("SwiftUI", "/System/Library/Frameworks/SwiftUI.framework/SwiftUI"),
                   ("swiftCore", "/usr/lib/swift/libswiftCore.dylib")]:
    (root / (name + ".tbd")).write_text(
        "--- !tapi-tbd\n".replace("\\n", "\n") +
        "tbd-version: 4\ntargets: [ x86_64-macos ]\n" +
        "install-name: " + path + "\nexports:\n  - targets: [ x86_64-macos ]\n" +
        "    symbols: " + json.dumps(groups[name]) + "\n...\n")
PY
cat > "$tmp/text-stage.c" <<'EOF'
extern long write(int, const void *, unsigned long);
void xb16_text_stage(int number) {
    switch (number) {
    case 1: write(1, "TEXT_MAIN\n", 10); break;
    case 2: write(1, "TEXT_BEFORE_INIT\n", 17); break;
    case 3: write(1, "TEXT_AFTER_INIT\n", 16); break;
    case 4: write(1, "TEXT_BEFORE_DESTROY\n", 20); break;
    case 5: write(1, "XB16_SWIFTUI_TEXT_OK\n", 21); break;
    }
}
EOF
"$bin/clang" "${cflags[@]}" -c "$tmp/text-stage.c" -o "$tmp/text-stage.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/text-run.o" "$tmp/text-stage.o" "$tmp/SwiftUI.tbd" "$tmp/swiftCore.tbd" "$here/../../xb10/libSystem.tbd" -o "$out/swift-text"
# Build a relocatable app with its own framework and the captured Swift edit.
editor="$here/../../xb16"
app="$out/XB16Editor.app/Contents"
kit=XB16Kit.framework/XB16Kit
"$bin/clang" "${cflags[@]}" -I"$here" -c "$editor/live_editor.c" -o "$tmp/live.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/live.o" -o "$out/xb16-live"
"$bin/clang" "${cflags[@]}" -fblocks -c "$editor/xpc.c" -o "$tmp/xpc.o"
"${ld64[@]}" "${ldflags[@]}" "$tmp/xpc.o" -o "$out/xb16-xpc"
mkdir -p "$app/MacOS" "$app/Frameworks/XB16Kit.framework"
"$bin/clang" "${cflags[@]}" -c "$editor/kit.c" -o "$tmp/kit.o"
"${ld64[@]}" -arch x86_64 -platform_version macos 13.0 13.0 -dylib \
  -install_name "@rpath/$kit" -L"$here/../../xb10" -lSystem "$tmp/kit.o" -o "$app/Frameworks/$kit"
"$bin/clang" "${cflags[@]}" -I"$here" -c "$editor/editor.c" -o "$tmp/editor.o"
"${ld64[@]}" "${ldflags[@]}" -rpath @executable_path/../Frameworks \
  "$tmp/editor.o" "$app/Frameworks/$kit" -o "$app/MacOS/XB16Editor"
PYTHONPATH="$here/../../../src" python3 "$editor/package.py" "$out"
# Separate static-only fixture: force chained imports without changing the guest editor.
"${ld64[@]}" "${ldflags[@]}" -fixup_chains -rpath @executable_path/../Frameworks \
  "$tmp/editor.o" "$app/Frameworks/$kit" -o "$tmp/xb16-chained-editor"
PYTHONPATH="$here/../../../src" python3 - "$tmp/xb16-chained-editor" "$app/Frameworks/$kit" "$out/xb16-chained-validation.json" <<'PY'
import json, sys
from pathlib import Path
from xcodebridge.launch_inventory import chained_symbol_inventory
from xcodebridge.macho import parse_file
exe, kit, output = map(Path, sys.argv[1:])
name = "@rpath/XB16Kit.framework/XB16Kit"
with_provider = chained_symbol_inventory(exe, {name: parse_file(kit)})
without_provider = chained_symbol_inventory(exe, {})
def records(report):
    return [i for s in report["slices"] for i in s["imports"]
            if i.get("symbol_name") == "_xb16_insertion"]
assert any(i["resolved"] for i in records(with_provider)), with_provider
assert any(i["status"] == "dependency_image_not_supplied"
           for i in records(without_provider)), without_provider
report = {"with_provider": with_provider, "without_provider": without_provider}
output.write_text(json.dumps(report, indent=2) + "\n")
print("XB16 chained validation", json.dumps(report), flush=True)
PY
(cd "$out" && sha256sum swift-* window load-* metal-device webkit-config metal-buffer quartz-layer cg-bitmap swiftui-symbol swiftui-metadata swiftui-layout swiftui-init-symbol xb16-live xb16-xpc \
  XB16Editor.app/Contents/{MacOS/XB16Editor,Frameworks/XB16Kit.framework/XB16Kit,Info.plist,Resources/*} \
  > xb11.sha256)
