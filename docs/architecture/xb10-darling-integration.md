# XB10 — upstream Darling Nightly integration

Status: XB10 runtime validation passed on Linux and Windows WSL2 in Actions run [52524866776](https://github.com/shton13275-2/XcodeBridge/actions/runs/52524866776), 2026-12-29 JST. Both fixtures emitted the expected token and exited 23; Windows reported kernel 6.18.58.1-microsoft-standard-WSL2. Python tests and Mach-O LLVM cross-check also passed. XB9-126 remains unchanged at
`fb3c182f32a55ce127fb5170985d6cef689e17b2` (PR #168). XB10 is stacked on that
commit rather than replacing the independently tested XB9 code.

## Upstream reuse and lock

The official [Nightly download index](https://downloads.darlinghq.org/) listed
the 2026-12-28 build `589edfaa27` at the time of selection (2026-12-29 JST).
`config/darling-nightly.json` pins the official Mach-O and x86_64 host archives,
their byte lengths, and SHA-256 digests from the same day's upstream SHA256SUMS:

- Mach-O: 344695140 bytes, bcc38d2aa6ea1c2f76552cb3b077b7f66cee1505cf68075a0030f7feef3a6b24
- Host: 6583436 bytes, 6987610aaea6582e84d52033d906c5b942a8b5e5f39b766be5852b791e0677c4

The downloader verifies both files before extraction, uses HTTPS and fails closed
if the nightly disappears or verification fails. The upstream index retains
nightlies for seven days; a repeatable installation is conditional on upstream
availability. Update the lock in a reviewed commit; no silent latest-build fallback.
The hashes establish integrity against the published manifest, not a signature.

Host dependencies and archive layout follow the [official build and installation
instructions](https://docs.darlinghq.org/build-instructions.html). Both archives are
installed on disposable Ubuntu 26.04 x86_64 runners only. WSL2 additionally
requires a confirmed Microsoft WSL2 kernel and Ubuntu 26.04; no fallback to WSL1
or unverified distro upgrade. Hosted nested virtualization may be unavailable.

## CI acceptance

| Gate | Evidence |
| --- | --- |
| SDK-free build | Open-source LLVM cross-compiles and links the two project-owned C fixtures with a minimal synthetic text stub; no Apple headers or SDK. |
| Linux and WSL2 CLI | Existing `scripts/probe_darling.py` verifies Darwin uname, x86_64 Mach-O header, success marker and exit 23. |
| Foundation | Same harness, fixture dynamically loads the upstream Foundation and Objective-C runtime and verifies NSString round-trip. |
| Framework inventory | File existence only; does not establish Swift, AppKit or SwiftUI behavior. |

The workflow uploads installation logs, per-fixture JSON, inventory and host
diagnostics where available. A blocked host, unavailable archive or failed
fixture is a failure, not a pass. Linux and WSL2 are separate jobs.
The prior XB7 Ubuntu 24.04 workflow and its June release pin stay untouched as a
historical baseline, not a controlled head-to-head benchmark.

## License boundary and next steps

Follow [XB7 Apple SDK license gate](xb7-apple-sdk-license-gate.md).
No Apple Xcode, SDK, proprietary framework, dyld shared cache, Apple credentials
or Apple binaries are downloaded, staged or redistributed by XB10. Only upstream
official freely distributed Darling archives are used; do not republish them as
XcodeBridge. Review upstream component-specific notices before any redistribution
or incorporation of source. See [Darling repository](https://github.com/darlinghq/darling).
The fixtures and synthetic linker declarations are original XcodeBridge test
material, not derived from Apple SDK files. Report failed or missing functionality
before adding independent shims. Reuse the upstream runtime and existing probe
harness instead of replacing the independent XB9 research with unverified stubs.
Passing these gates is not evidence of Xcode launch, xcodebuild, SwiftUI, iOS
compilation or signing support. Subsequent work should test upstream toolchain
availability and specific open API behavior, then record gaps against XB9.
