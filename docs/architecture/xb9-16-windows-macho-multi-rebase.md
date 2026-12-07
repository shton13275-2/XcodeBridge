# XB9-16: Windows Mach-O multiple in-image pointer rebases

## Purpose

Extend the XB9-15 synthetic Mach-O probe to three in-image pointer fixups. The fixture exercises both immediate-count and ULEB-count classic dyld rebase opcodes, including consecutive locations and a separate location.

## Public format references

The opcode semantics and command structures are checked against Apple's public sources:

- https://github.com/apple-oss-distributions/dyld/blob/main/common/MachOAnalyzer.cpp
- https://github.com/apple-oss-distributions/dyld/blob/main/src/ImageLoaderMachOCompressed.cpp
- https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/EXTERNAL_HEADERS/mach-o/loader.h

No Apple SDK, Xcode package, Apple framework binary, private header, or third-party source is used.

## Fixture

`tests/xb9/generate_macho_multi_rebase_fixture.py` creates four fixed-size synthetic x86_64 images with __TEXT, __DATA, and __LINKEDIT:

- `valid.macho`: three pointers at __DATA offsets 0, 8, and 0x18, targeting __TEXT offsets 0x1000, 0x1000, and 0x1010.
- `bad-offset.macho`: the first fixup starts at the end of __DATA.
- `truncated-uleb.macho`: the final ULEB count has no terminating byte.
- `bad-target.macho`: one pointer targets outside the permitted __TEXT range.

The valid opcode stream uses SET_TYPE_IMM (pointer), SET_SEGMENT_AND_OFFSET_ULEB, DO_REBASE_IMM_TIMES (two consecutive pointers), a second segment-offset selection, DO_REBASE_ULEB_TIMES (one pointer), and DONE.

The two synthetic entries return 42 and 43. These are test stubs, not Darwin entry points.

## Windows probe

`tests/xb9/windows_macho_multi_rebase_probe.c` validates the exact Mach-O layout, load commands, segment protections, dyld-info bounds, supported opcode subset, ULEB termination, fixup locations, duplicate locations, and original pointer targets before allocation.

It maps the image read/write, applies the actual Windows mapping address to each of the three pointers, then sets __TEXT read/execute, __DATA read/write, and __LINKEDIT read-only. It verifies every relocated pointer and calls only the two fixed synthetic entries.

Malformed fixtures must be rejected before allocation. Unsupported opcodes and unexpected layouts are rejected.

## Tests and CI

Focused Python tests:

```sh
python -m unittest discover -s tests -p test_generate_macho_multi_rebase_fixture.py -v
```

Windows workflow: `.github/workflows/xb9-windows-macho-multi-rebase.yml`, using Windows 2025 x64 and MSVC with /W4 /WX.

## Verified result

Verified against implementation head `5963df22277cbb9b7d83ec145d0cfee6183ccee0`:

- Windows 2025 x64 / MSVC workflow [#47730416737](https://github.com/actions/runs/47730416737), job `146338271096`: success.
- Focused Python fixture tests: success.
- MSVC compile with `/W4 /WX`: success.
- Valid image: the two fixed synthetic entries returned `42` and `43`; all three pointers were rebased and verified against the actual Windows mapping address.
- Invalid data offset, truncated ULEB count, and out-of-range pointer target: each returned `invalid_rebase` and was rejected before allocation.
- Required marker: `XB9_16_WINDOWS_MACHO_MULTI_REBASE_OK`.
- Evidence artifact: [#16020539094](https://github.com/actions/runs/47730416737/artifacts/16020539094).
- Repository-wide Python workflow [#47730416827](https://github.com/actions/runs/47730416827): success.

The initial Windows attempt caught two uninitialized command structures at compile time; these were initialized. A subsequent run exposed a fixture-writing mistake at the third pointer offset; the generator and its unit test were corrected before the successful run.

The stage is complete for this deliberately narrow synthetic fixture only. It is not evidence that arbitrary Mach-O files or Xcode can run on Windows.

## Explicit limitations

This is a test-only subset. It does not implement general dyld, all classic rebase opcodes, chained fixups, binds, dylib loading, @rpath, arbitrary Mach-O binaries, Darwin process startup, Mach IPC, Apple Objective-C/Swift ABI, Foundation, CoreFoundation, AppKit, CoreGraphics, Metal, code signing, sandboxing, or Xcode IDE launch. A pass proves only the generated synthetic fixture on the tested Windows runner.

No Apple SDK, Xcode package, Apple framework binary, or private Apple component is downloaded, installed, cached, or uploaded.
