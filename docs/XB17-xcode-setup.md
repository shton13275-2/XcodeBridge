# XB17: local Xcode acquisition and launch preparation

This stage connects the existing local app preflight/launch harness to a local
setup command. It does not change the CI policy: hosted CI transfers only
diagnostic metadata, never Xcode or Apple SDK artifacts. Actual archive acquisition/extraction and the non-macOS Xcode launch are blocked in hosted GitHub Actions. XB18 adds an in-place native macOS reference on the already-installed runner Xcode, without copying any Apple bytes to other jobs. Use only authorized local material and a normal unprivileged user.

## Verified baseline (before this change)

- XB16 actual Xcode inventory #39 (52766366676, commit 686b31c) passed
  inventory, compare and WSL2 runtime. Manual #38 also passed.
- Python tests #628 passed; the older/latest other CI failures were inspected:
  the Darling guest verification gate failed, LLVM cross-check was cancelled,
  and Windows ABI inventory was cancelled with dependent checks skipped.
  These are separate from the successful XB16 inventory.
- No Xcode process has been verified on Windows.

## One-command preparation

From the checked-out repository in WSL2, with Python 3.11+ and Darling
already installed, run:

    PYTHONPATH=src python3 -m xcodebridge.xcode_setup --output build/xb17/setup.json

By default the command searches ~/.local/share/xcodebridge, ~/Applications,
~/Downloads and /Applications for Xcode*.app, or user-provided --search-dir
locations. It verifies the bundle identifier, contained entry path and
x86_64 executable header (including universal binaries). It never executes
anything by default. If multiple bundles match, specify --bundle or --version.
Headers and identifiers are structural checks, not signature verification.

To use an official XIP already obtained locally from
https://developer.apple.com/download/all/, supply a trusted independently
obtained expected SHA-256. Apple may require account sign-in in the browser.
No password or account cookie is collected by XcodeBridge. For Linux/WSL2,
install libarchive-tools (bsdtar), for example with
`sudo apt install libarchive-tools` on Ubuntu. The default XAR/PBZX decoder
is now in-tree and uses Python's standard library. No external decoder script
is needed. The optional --extractor switch remains available for a locally
reviewed compatible decoder. Current Xcode archive compatibility has not
yet been verified.

    PYTHONPATH=src python3 -m xcodebridge.xcode_setup \
      --archive /path/to/Xcode.xip --sha256 EXPECTED_SHA256 \
      --version 26.6 \
      --output build/xb17/setup.json

Use the WSL Linux filesystem (not /mnt/c) for the output workdir to preserve
Unix permissions and links. Provide enough storage for both the large XIP
and the expanded bundle. The archive is hashed before extraction into a
fresh temporary directory; both decoder and extractor must succeed, and
the prepared bundle is published without replacing an existing destination.
An expected digest is not an Apple signature verification. Do not use a
hash calculated only from an untrusted download as proof of authenticity.
On macOS the command invokes the system xip utility instead of the Linux
decoder; this route only prepares the bundle.

For an official direct HTTPS download URL that works without credentials:

    PYTHONPATH=src python3 -m xcodebridge.xcode_setup \
      --download-url 'OFFICIAL_DIRECT_XIP_URL' --sha256 EXPECTED_SHA256 \
      --output build/xb17/setup.json

Only the explicitly allowed Apple download hosts and HTTPS redirects are
accepted. Non-XIP responses (including login pages) are rejected; download
manually through Apple's official authenticated page in that case.
An existing archive is reused only after digest validation. No URL,
credential, or proprietary artifact is uploaded. The tool does not select
or invent a latest version/download URL.

## Launch diagnostic

Add --execute to the preparation command, or run after preparation:

    PYTHONPATH=src python3 -m xcodebridge.xcode_setup \
      --execute --timeout 60 --version 26.6 --output build/xb17/launch.json

The launcher is the existing xcodebridge.app_launch, using the actual local
bundle through Darling. Use --darling to override its executable path.
If diagnosing headless display initialization with Xvfb, run from a normal
user shell with WAYLAND_DISPLAY unset and an explicit Xvfb display (as in
the XB16 CI harness). Neither WSLg nor actual Xcode windows are validated.

A timeout or exit records a launcher outcome, not confirmed Xcode execution.
The report deliberately keeps xcode_executed/runtime_verified false pending
independent evidence. The default setup launch now uses entry-only preflight. Add --full-preflight
to scan every bundle Mach-O file before launch. The entry must still parse
and include an x86_64 MH_EXECUTE slice; a blocked scan is not a runtime result.
Inspect the local JSON for the first blocker. Do not upload private bundle contents or arbitrary
local launch logs; manually review any diagnostics before sharing.

## Validation

    PYTHONPATH=src python3 -m unittest discover -s tests -p test_xcode_setup.py -v

Tests use synthetic headers, fake archives, and mocked external commands.
They do not fetch, extract or execute Apple software. Real authenticated
download, real XIP extraction on WSL2 and actual Xcode execution remain
unverified. Python CI is triggered by the changed source and tests.


## XB17-2: integrated streaming decoder

Baseline CI on f8931f0: Python #629, LLVM #447, Windows API #535 and
XB16 inventory #40 all passed. All three XB16 inventory jobs passed.
Darling integration #94 had a separate failing guest verification gate;
its other runtime verification jobs passed.

The decoder reads the XAR v1 compressed table, accepts one raw top-level
Content member, and streams PBZX XZ/stored chunks into bsdtar. It rejects
invalid ranges, multiple Content entries, unsupported encodings, truncated
chunks, bad XZ streams and expanded-length mismatches. Memory limits are
64 MiB per table/chunk and 256 MiB for the XZ dictionary; total decoded
output is capped at 128 GiB. These are bounds on the decoder, not a total
process memory or available disk guarantee. It does not perform XAR
signature authentication. The existing trusted SHA-256 requirement and
host-only actual archive policy are unchanged.

Format reference: https://docs.rs/pbzx/latest/pbzx/format/struct.PbzxHeader.html
and https://github.com/bitcoin-core/apple-sdk-tools/blob/master/extract_xcode.py.
The implementation is independent of these projects. It accepts the
documented chunk-length variant; unsupported archive layouts fail closed.

Apple confirmed Xcode 26.6 build 17F113
(https://developer.apple.com/news/releases/release-20260625a/).
The release catalog distinguishes Universal and Apple Silicon downloads
(https://xcodereleases.com/); use the Universal variant for this x86_64 route.
No independently verified digest or archive has been obtained for that
release in this environment.

Validation: eight setup tests and five decoder tests passed locally.
Two additional Linux extraction tests (synthetic CPIO with executable and
symbolic link, and parent-traversal rejection) were skipped locally because
bsdtar is absent. Python CI now explicitly installs libarchive-tools to run
both tests. Neither these fixtures nor successful CI establish that the
actual Apple XIP uses the supported layout or that Xcode launches.

## XB17-3: launch command alignment

Python CI #630 passed 360 tests, including all seven XIP decoder tests. Inventory #41 passed all three jobs. The local app launcher now uses the same explicit Darling shell route as the verified XB16 runtime probe, with exec and shell quoting for bundle paths containing spaces. The mock launch test checks the command and preserves exit/timeout/error reporting. Actual Xcode acquisition and execution remain unverified; no Apple archive is transferred to CI. Darling integration #95 failed separately.

## XB17-4: pinned Universal acquisition reference

Target: Xcode 26.6 (17F113), Universal, not Apple Silicon-only.
Official account download link (listed by xcodereleases.com):
https://developer.apple.com/services-account/download?path=%2FDeveloper_Tools%2FXcode_26.6%2FXcode_26.6_Universal.xip

Expected SHA-256 from GitHub Actions runner-images toolset-26.json, x64 entry for 26.6+17F113:
`3f7e2985a080d6166f178034a76a7e7a24e5e64a31f36772f9a3f55e27c94591`
Source: https://github.com/actions/runner-images/blob/main/images/macos/toolsets/toolset-26.json

After downloading through the official Apple page, run locally in WSL2:

    PYTHONPATH=src python3 -m xcodebridge.xcode_setup --archive ~/Downloads/Xcode_26.6_Universal.xip --sha256 3f7e2985a080d6166f178034a76a7e7a24e5e64a31f36772f9a3f55e27c94591 --version 26.6 --execute --output build/xb17/setup.json

Adjust the archive path to its actual location. The same digest can be supplied with --download-url for a working official HTTPS URL. The account download endpoint could not be accessed by the research tool; anonymous download and actual archive digest, extraction and execution remain unverified. No authentication bypass or credentials collection. XB17-3 Python and LLVM CI passed; inventory and Darling CI were still running when checked.

## Actions-only feasibility gate

XB16 inventory now records installed Xcode allocated size (du -sk) and source filesystem free space; the Windows job records host drive capacity and WSL filesystem capacity before and after Darling installation. These are measurements, not a transfer test. WSL virtual disk free space does not guarantee physical Windows storage. No Xcode binaries are uploaded by this change. Actual transfer and launch remain unverified.

## XB17-5: launch-path smoke and first runtime diagnostics

Baseline: inventory manual #46 (52779149889) passed all three jobs on
1e0a5d6; both runtime probes resolved 32/32 entry imports. Python #633
and Windows API #539 passed. Darling #98 failed separately and LLVM #451
did not pass. No Xcode process was run.

- The opt-in setup launcher now scans the entry image only by default;
  full-bundle dependency inspection is available with --full-preflight.
  Both modes reject invalid entry paths, parser errors within the selected
  scope and missing x86_64 executable slices. Entry-only mode deliberately
  does not claim that any other bundled image is compatible.
- The launch report identifies explicit missing-library and missing-symbol
  messages when present, timeout, process-launch error or unclassified
  exit. A zero exit is not proof of an actual Xcode window.
- The existing XB16 Linux and WSL2 comparison workflow additionally
  builds an XcodeBridge-owned SDK-free Mach-O probe and puts it into a
  temporary .app with a space in its path. It invokes the same entry-only
  launch API as XB17 and requires exit zero and the ordered
  OBJC_OK / FOUNDATION_OK / APPKIT_OK markers. The fixture is not Xcode.
- Both hosts must pass this additional gate. The existing entry-import
  and AppKit initialization gates are retained; report field
  bundle_launch_probe records fixture evidence. No proprietary bundle,
  Apple SDK or actual Xcode process is added to hosted CI.

WSL2 now also installs libarchive-tools and runs the seven synthetic XIP
tests as the ordinary guest test user, including real extraction and
parent-path traversal rejection. A test failure fails the WSL2 job;
wsl-xip-tests.log retains the outcome. The Ubuntu setup step has its own
eight-minute timeout (manual #46 completed setup in under a minute).

Actual Xcode invocation still requires an authorized local Xcode bundle.
The new CI gate validates launch plumbing, not Xcode startup or WSLg.


## XB18: real native baseline and explicit developer environment

Baseline at 267f89a: Python #634 passed all 362 tests; LLVM #452 and
Windows API #540 passed. Automatic inventory #47 had a cancelled first
job, but manual #48 (52785561125) passed all three jobs and supersedes
that result. Both Linux and WSL2 resolved the 32 entry imports, launched
the SDK-free .app through the XB17 launch API, and initialized AppKit;
all seven synthetic XIP tests passed under WSL2. Darling #99 still
failed only its independent guest compiler gate: the default xcrun
attempted the absent /Library/Developer/CommandLineTools/usr/bin/xcrun
on both hosts.

- The local Xcode launcher now sets DEVELOPER_DIR to the selected
  Xcode.app's contained Contents/Developer directory using its guest
  /Volumes/SystemRoot path. No global xcode-select state is changed.
  It separately records a bounded xcrun --find swiftc result before
  the actual launch; failure does not prevent the GUI attempt.
  --default-developer-dir restores the earlier launch environment
  for comparison. The new setting does not prove that xcrun works.
- The same SDK-free Mach-O bundle in the inventory workflow now
  verifies DEVELOPER_DIR inside its process, including a path with
  spaces. Both hosts require DEVELOPER_DIR_OK in addition to the
  three original Objective-C/Foundation/AppKit markers.
- The macOS inventory job now records xcode-native-reference.json
  for its already-installed Xcode: actual entry parser outcome,
  native xcrun --find results for swiftc/xcodebuild/xcrun, and
  whether the actual native executable starts and remains running
  during a 12-second observation. The process started by this probe
  is terminated after observation. No GUI window, Xcode completion,
  debugger, or Windows execution is inferred from process survival.
- The same macOS reference checks the pinned official Universal XIP
  account URL with a four-byte Range request, reads only archive
  magic, and records the response category (including rejected
  redirect, non-XAR, HTTP error or network error). It never downloads
  the archive to disk, sends login data or bypasses account access.
  A recognized header alone does not establish that the full archive
  is accessible or matches SHA-256.
- Native observations are informational; Linux/WSL2 synthetic
  runtime gates still determine their compatibility test outcome.
  Raw native process logs and proprietary software are not uploaded.

The existing local preparation command from XB17-4 now selects the
bundle's developer environment automatically. To launch an already
prepared authorized bundle without re-downloading or re-extracting:

    PYTHONPATH=src python3 -m xcodebridge.xcode_setup --bundle "$HOME/.local/share/xcodebridge/Xcode.app" --version 26.6 --execute --timeout 60 --output build/xb18/first-launch.json

The source must actually exist. The JSON remains local: examine
launch.guest_toolchain, launch.diagnostic, launch.exit_code, launch.stdout and launch.stderr.
A valid exit or timeout alone is still not proof of Xcode boot.
The hosted non-macOS CI restriction remains: no Xcode archive or
bundle transfer to those jobs. An actual Xcode input available in
an authorized WSL2 test environment is the remaining requirement.

## XB17: opt-in encrypted runner transfer

Manual inventory dispatch with transfer_xcode=true and repository secret XB17_TRANSFER_KEY (a strong random passphrase) packages the installed runner bundle as a GPG AES256 encrypted tar, retains the ciphertext artifact for one day, decrypts inside WSL2, extracts as the ordinary test user and attempts the actual entry with the existing launcher. Only a reduced diagnostic summary is uploaded. Ordinary PR CI remains metadata-only. This explicit workflow route uses app_launch rather than the local-only xcode_setup command. No Apple account credentials are used. Transfer, disk capacity, GPG availability and actual launch remain unverified. A launch diagnostic is not a window or successful startup. The earlier XB18 label refers to an XB17 follow-up, not a new final stage.

### XB17 extraction follow-up

Run 52874298864 completed encrypted transfer and decryption but GNU tar reported SCHILY.fflags warnings, read-only filesystem errors and a segmentation fault. Switch to bsdtar with --no-fflags and no owner restoration, preserve default secure extraction checks, report GPG progress and pv archive-read progress, disk free space and phase boundaries, and extend the transfer step to 70 minutes. Root cause of the read-only filesystem is not established; the new path is unverified. No change to the encryption key or ordinary PR transfer policy.

### XB17 streaming transfer optimization

Run 52881172585 decrypted 11555 MiB successfully but the local TAR read failed at 75% with EIO and a bus error. Package with parallel zstd level 3 before encryption; stream GPG output through zstd, pv and bsdtar directly into a fresh staging directory, with pipefail and no launch until all pipeline stages succeed. No SDK exclusions. On failure capture filesystem and kernel diagnostics before cleanup. This avoids the intermediate plaintext TAR write/read; speed and filesystem reliability remain unverified. Existing encrypted artifacts are not compatible with this new format; dispatch a fresh run.

### XB17 actual loader diagnostics

Run 52886337366 completed streaming extraction in 11m03s and attempted actual Xcode execution; exit 134, reported_missing_symbol, guest toolchain failed. Preserve bounded loader and xcrun diagnostic lines in the summary artifact and CI log, with temporary staging paths redacted. No compatibility fix is claimed until the missing symbol is identified. Add a synthetic diagnostic filtering test.


### XB17 Accelerate symbol triage

Manual run [52889228691](https://github.com/shton13275-2/XcodeBridge/actions/runs/52889228691)
completed streaming extraction of Xcode 26.6 and attempted launch in WSL2.
Exit 134 was classified as a missing symbol: SceneKit under
Contents/SystemFrameworks referenced `_vImageDecodeVectorHalf`, expected
in `/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate`.
The green workflow recorded the diagnostic; Xcode startup did not succeed.

The inventory now includes SystemFrameworks and records unique imports
from Accelerate and its subframeworks for all inventoried x86_64 images
with a matching direct dependency. Provider abbreviations must match
unambiguously; errors and unparsed lines are recorded. Weak imports
remain weak only if every observed consumer imports them weakly.
The Linux static comparison records direct exports, reexports, external
definitions, provider inspection errors or missing observations, not
proof of runtime binding. The scope is Accelerate imports in the four
inventoried framework directories and the main executable, not every
Xcode plugin or the full transitive OS dependency graph.

Both Linux and WSL2 run the existing SDK-free dlsym probe against
these providers, checking the previously reported blocker first and
grouping lookups in batches of at most 64, with a 25-second timeout per
batch and a total budget of 16 batches. Imports outside the budget
remain explicitly untested; provider-open failure and incomplete probes
are distinct from a negative dlsym result. The blocker is checked even
if the current inventory does not observe it, with historical provenance.
Results are additive in the existing comparison.json and runtime-symbols.json
artifacts under accelerate_symbols. They do not alter entry-probe gates
or transfer policy and do not require encrypted Xcode transfer.

Only symbol lookup is performed, not invocation or behavioral testing.
The function's ABI and contract are not established; no unverified stub
or implementation is supplied. The runtime results on Darling and
the latest installed Xcode inventory still require CI validation.


### XB17 native Accelerate reference

The macOS inventory now performs x86_64-only native dynamic symbol lookups for the three required missing Accelerate imports and the legacy dsyev_ entry point. Results are saved as xb17-native-accelerate.json. This is a lookup-only reference, not ABI validation or a compatibility implementation; no unknown function is called. The runner must support x86_64 execution.


### XB17 DSYEV native numerical reference

Run 52895862211 confirmed all four native x86_64 exports. The next inventory compares the legacy and NEWLAPACK LP64 DSYEV entry points on a symmetric 2x2 matrix with expected eigenvalues 1 and 3, requiring INFO=0. This is a native reference only, not a Darling implementation or comprehensive ABI validation. vImage remains lookup-only.


### XB17 Darling DSYEV numerical reference

Native run 52897386395 confirmed INFO=0 and eigenvalues 1,3 for both entry points. The SDK-free Darling probe now independently resolves and calls both known LP64 DSYEV symbols, with a 25-second timeout per process and explicit missing/numerical failure markers. This is informational and does not change the existing entry gate. No vImage function is called and no compatibility shim is installed yet.


Run 52898976783 failed linking the SDK-free DSYEV fixture with undefined _memset; WSL2 was skipped. Use explicit volatile scalar initialization rather than aggregate initialization to avoid compiler-generated memset for these arrays. Numerical behavior is unchanged; the next CI must verify the fix.


Run 52900712693 passed all three inventory jobs after the memset fix. Both Darling hosts resolved legacy dsyev_ but returned numerical failure (22); NEWLAPACK was unresolved (21). The fixture now logs INFO and both actual eigenvalues through dynamically resolved printf, without adding a static SDK dependency. This does not repair LAPACK or change the gate.


### XB17 upstream DSYEV compatibility candidate

Inventory run [52908832357](https://github.com/shton13275-2/XcodeBridge/actions/runs/52908832357)
passed on all three jobs but the Linux and WSL2 runtime logs each recorded
`dsyev_` returning INFO=-999 and eigenvalues 0,0; `dsyev$NEWLAPACK`
was unresolved. The pinned Darling revision 589edfaa27 contains the
legacy DSYEV stub in LAPACK.c. Upstream Darling commit
[e83c79472154](https://github.com/darlinghq/darling/commit/e83c79472154e1f8defaf2c828b192dd4624c4ff)
(2026-12-29) replaces it with a double-precision symmetric eigensolver
and adds the NEWLAPACK entry point. The latest available official
Nightly observed on 2026-12-31, 20261229-cca9d807b4, predates that
change; its exact source still does not define the new symbols.

Rather than replace any installed system framework, the new independent
CI builds a **standalone candidate dylib** from precisely that upstream
GPL source file, downloaded directly from the public Darling repository
at the full commit SHA and checked against a pinned SHA-256. It also
builds an ELF candidate for an independent host check. Neither the
source nor the resulting GPL binary is vendored or uploaded by this
workflow. The workflow only publishes a result JSON. SDK-free build
declarations are intentionally limited to the standard C functions needed
by the candidate and probe. No Apple SDK or Xcode binary is transferred
or modified for this check.

The original XcodeBridge probe calls each of the three known LP64 DSYEV
entry points through the candidate library's explicit handle and tests
workspace query, both UPLO triangles with poisoned unused elements,
distinct eigenvalues, eigenvector residuals and orthogonality, stride
padding, eigenvalue-only mode, and invalid JOBZ (INFO=-1).
All three symbols passed the local Linux ELF test; a corrupted source
was rejected before compilation. Mach-O build and Darling guest execution
are required by [the independent candidate CI](../.github/workflows/xb17-dsyev-candidate.yml).
WSL2 candidate execution and binding from the real Accelerate provider
are not yet verified. The existing pinned installation is unchanged.

Reproduction on a disposable Ubuntu 26.04 x86_64 runner with the pinned
Darling installation and clang/lld/build-essential:

```sh
python3 scripts/xb17_dsyev_candidate.py --output xb17-dsyev-candidate.json
```

Use `--native-only --source /path/to/pinned/source.c` for an isolated
Linux check; the source hash is verified regardless of its origin.

The vImage upstream [merge fd55f3a](https://github.com/darlinghq/darling/commit/fd55f3a041213c405c71218fee37010920f9ac4e)
adds fail-loud placeholder exports, not the private packed-format
implementation. They abort if called; they do not establish vImage
behavioral compatibility. No unknown vImage ABI is guessed or called.
No claim of Xcode launch success is made.


### XB17 temporary Accelerate provider integration

[Candidate CI 52913080930](https://github.com/shton13275-2/XcodeBridge/actions/runs/52913080930)
passed: the ELF and Darling x86_64 Mach-O probes each passed all three
DSYEV names, including workspace, eigenvectors, both UPLO values, padded
stride, and INFO. The stock Accelerate provider was not modified in that run.

The next candidate CI additionally exercises the exact Accelerate
install name. The test makes an x86_64 copy of the installed **open-source
Darling** umbrella dylib, assigns a distinct ID at a sibling path, and
constructs a Mach-O overlay reexporting that original umbrella. Its own
export list contains only the three pinned upstream DSYEV names and
two upstream fail-loud vImage placeholder names. The vImage source is
separately fixed to fd55f3a041213c405c71218fee37010920f9ac4e and its
SHA-256 is verified; both functions abort if invoked and are strictly
lookup-only in our probe. The overlay is not a vImage implementation.

The test is opt-in and rejects any environment other than an explicitly
enabled disposable GitHub-hosted Actions runner. Neither an existing
user installation nor any Apple binary is modified by this test.
The original Darling file is moved aside before installing the overlay
and restored in a finally block; the restored original file's SHA-256
is checked and the temporary alias removed. No overlay binary is
distributed or published.

The independent SDK-free consumer links `dsyev_` and
`dsyev$NEWLAPACK` to the actual Accelerate install name, not a flat
namespace or the isolated candidate filename. The CI requires:

- Three known original exports (`vDSP_vadd`, `vImageBuffer_Init`,
  `cblas_ddot$NEWLAPACK`) resolve before the temporary overlay and
  remain resolvable afterwards.
- All three DSYEV names pass the independent numerical suite through
  the actual provider handle.
- Both direct LP64 imports compute eigenvalues 1 and 3 with INFO=0.
- Both vImage placeholders are present, without calling them; their
  behavioral status remains unimplemented.
- The original provider is restored byte-for-byte.

The existing inventory workflow also builds and exercises the pinned
**standalone** candidate in WSL2 without replacing Accelerate there.
Results are saved in its existing WSL2 artifact. This keeps WSL2
candidate validation separate from the Linux provider integration and
does not require Xcode transfer or credentials.

Local verification: the ELF numerical suite still passes; both new
consumer variants compile, Python and both workflow YAML documents parse,
and an invocation of the overlay outside disposable hosted CI is
rejected before compilation. The actual provider binding and WSL2
candidate execution are pending CI; no actual Xcode process is run.


### XB17 bounded dylib ID rewrite

Run 52914770873 passed all three jobs, including standalone DSYEV on WSL2. Run 52914770866 failed before provider installation because llvm-install-name-tool rejected LC_SEGMENT_SPLIT_INFO (0x1e). Replace that tool with a bounded thin x86_64 LC_ID_DYLIB string edit on the temporary copy only. Require the expected original ID and sufficient existing string space; preserve every other byte and reject malformed commands. Add a synthetic regression fixture containing 0x1e. Actual provider integration and any signature implications remain unverified; vImage is still unimplemented.


### XB17 WSL2 provider integration gate

Run 52916504352 passed the Linux provider overlay, two-level binding, preserved export checks and stock restoration. Run 52916504364 passed the standalone WSL2 candidate. Extend the existing disposable hosted Windows/WSL2 job to run the same overlay and restoration test, copying the direct consumer and installing LLVM tools. A temporary sudoers entry for the isolated CI user permits install/mv/rm only for the duration of the experiment (these commands are privileged and not suitable for persistent user installations); remove it on exit. Require github-hosted runner context. No overlay persists for actual Xcode launch; vImage remains abort-only and no real Xcode startup claim is made.


### XB17 vImage ABI evidence

Run 52918255092 passed all three jobs, including WSL2 provider overlay, two-level DSYEV binding and stock restoration. Add a bounded native x86_64 SceneKit call-site observation for the two unresolved vImage functions. Retain only instruction mnemonics/register classes and memory-operand flags, not raw disassembly or addresses. Direct calls may not be visible to otool; an empty result is inconclusive. This is evidence collection, not a verified ABI or functional implementation. No change to actual Xcode launch gate.


### XB17 native vImage entry observation (ABI not yet established)

Inventory run [52919305522](https://github.com/shton13275-2/XcodeBridge/actions/runs/52919305522) on d46ce77 passed all three jobs. Native x86_64 lookup resolved both vImage names; native DSYEV returned INFO=0 and eigenvalues 1,3. SceneKit call-site evidence found one call to each vImage name and register mentions in all six integer argument-register positions. Register mentions alone do not prove the parameter count, types, return contract or extra stack arguments. The actual Xcode transfer/launch steps were skipped in this run; the upstream vImage definitions remain abort-only.

Add an independent bounded LLDB observation on the installed macOS Accelerate. Compile a tiny x86_64 lookup helper with a known control function; stop the helper after dlsym and inspect symbol entry ranges without invoking either private vImage function. Only summarize register aliases, register/memory operand mentions, stack operand counts and the first control-transfer category. Stop at the first control transfer and cap observations at 48 instructions; do not retain addresses, raw operands, native instructions, or raw debugger output. Unavailable symbol range, debugger failure, or incomplete observations are inconclusive. Even a complete observation is not a verified ABI or behavioral test; no unknown function is called and no candidate implementation or actual Xcode launch gate is changed. The report is xb17-vimage-entry-evidence.json in the metadata artifact. Unit tests cover bounds, register grouping, privacy and an unavailable debugger; native evidence still requires macOS CI.


### XB17 temporary provider actual-launch diagnostic

The previous verified provider overlay restored stock Accelerate before the optional actual Xcode launch. The remaining unresolved vImage names are exported as upstream fail-loud placeholders only, while the DSYEV candidate has passed direct binding and numerical checks. Add a separate opt-in diagnostic route to determine whether actual launch advances beyond the loader or reaches the explicit vImage abort. Do not equate an exported symbol, a process exit, or a timeout with compatibility or a working Xcode window.

- Save the already-tested wrapper, stock alias and direct consumer with hashes locally on disposable WSL2 only, after the existing binding and restoration checks succeed. No overlay binaries are uploaded.
- Remove the temporary test sudoers entry before the new root-owned orchestration runs. Automatically perform an additional direct binding and preservation check as the ordinary CI test user, with a scrubbed child environment, and restore stock Accelerate; retain only the JSON verification report.
- For a manual inventory dispatch, select both transfer_xcode and probe_accelerate_overlay to repeat the direct check and attempt the actual Xcode executable with that temporary provider. The transfer is still explicit; the overlay flag defaults to false. Do not use a persistent host or modify user installations. The root orchestrator rejects stale files, mismatched original/provider hashes and remaining sudo access. The guest app and report parsing execute unprivileged. Stop Darling and restore the original provider even on an ordinary launch failure or interrupted process; a force-killed runner cannot guarantee cleanup, hence hosted disposable runners only.
- Save the filtered actual launcher summary and xb17-actual-overlay.json; a fail-loud message from either vImage symbol is now classified as reported_vimage_unimplemented rather than missing symbol. Neither vImage function is implemented by this change. A new actual launch is not attempted in ordinary CI.
- This is still XB17, not a new project stage. Unit tests and new runtime verification must pass before using the opt-in route.

### XB17 native debugger-independent entry evidence

The macOS job in run [52952479917](https://github.com/shton13275-2/XcodeBridge/actions/runs/52952479917/job/163945308752) completed, but its native LLDB observation was inconclusive because the subprocess timed out. The two native SceneKit call sites were still observed. Add a separate x86_64 lookup helper that uses dladdr to require the named symbol's entry identity, checks its own executable memory region with mach_vm_region, and reads at most 96 bytes with mach_vm_read_overwrite without executing the functions. Locally decode the bounded bytes in a temporary object using the macOS toolchain and summarize only register/memory operand presence up to the first control transfer. A symbol end and parameter types remain unknown; observations are not ABI verification. Neither raw bytes nor disassembly are logged, committed or uploaded. Report xb17-vimage-inprocess-evidence.json; any missing symbol identity, unreadable region, timeout, or tool failure is inconclusive. The old LLDB observation remains independent.


### XB17 WSL2 guard and native timeout follow-up

Run [52954444268](https://github.com/shton13275-2/XcodeBridge/actions/runs/52954444268) on 3c1074e: native inventory and Linux comparison succeeded; the WSL2 candidate reached DSYEV_TWO_LEVEL_BINDING_OK and restored the stock provider before the separate root orchestration refused to proceed with "guest sudo denial was not established". No new actual Xcode process was attempted. The denial text itself was not recorded, so its precise variant is unknown. Recognize the documented sudo/sudo-rs denial forms naming the dedicated user, require exit status 1, reject NOPASSWD or unknown output, and check that the test account has no supplementary groups. Report the policy status and exit value instead of guessing from an unrecognized message. Keep the existing prohibition on a remaining temporary sudoers entry.

The native inventory also recorded both a timed-out LLDB process and a later timed-out debugger-independent probe. Make LLDB a separately opted-in manual observation and run the debugger-independent probe first. Use bounded process-group termination, file-backed captured output and a partial diagnostic report before each phase; emit only validated phase markers. After verifying the readable executable memory region, access the bounded span directly instead of issuing a second Mach VM read syscall. The exact phase of the previous native hang was not established. No unknown vImage function is called or implemented; keep all evidence inconclusive until a real ABI and behavior are established.

Darling run [52954444247](https://github.com/shton13275-2/XcodeBridge/actions/runs/52954444247) passed XB15, XB16, live completion, AppKit and XPC verification on both hosts; the independent guest compiler gate still failed on the missing default xcrun/CommandLineTools path. This is not evidence of an actual Xcode window.

### XB17: explicit xcrun / compiler provider comparison

At `6453e76`, Darling run [52963794568](https://github.com/shton13275-2/XcodeBridge/actions/runs/52963794568)
passed the host-produced Swift, XB15, XB16, AppKit, XPC and live editor checks on
Linux and WSL2; the independent guest compiler check failed on both. The WSL2
nightly inventory showed the default shim attempting a missing Apple CLT
`usr/bin/xcrun`; explicitly selecting DarlingCLT located its `ld`, but not
`swiftc`, and found zero Swift module files. An existing /usr/bin/swiftc
shim is not a compiler. These are independent blockers, not a successful
Xcode launch.

The pinned Darling source [xcselect.c](https://github.com/darlinghq/darling/blob/589edfaa27/src/xcselect/xcselect.c)
checks DEVELOPER_DIR (requiring a resolver library or executable), then
selection files and directories. A directory-only Apple CLT fallback can
precede DarlingCLT. It attempts libxcrun first, then a developer-local xcrun.
The pinned [DarlingCLT resolver](https://github.com/darlinghq/darling/blob/589edfaa27/src/clt/xcrun.c)
implements --find and sibling tool discovery. Apple's
[developer directory documentation](https://developer.apple.com/documentation/xcode/configuring-command-line-tools-settings)
distinguishes the two installations and supports a process-local override;
Xcode-only tools such as xcodebuild cannot be supplied by Apple CLT alone.

- The independent guest Swift probe records default (unset override), explicit
  DarlingCLT and explicit Apple CLT selection, shim lookups for swiftc, clang,
  ld and xcodebuild, plus local resolver lookups when present. Prefer a
  verified DarlingCLT compiler only if resolution is within its developer
  root and its version invocation succeeds. Retain strict compilation,
  x86_64 Mach-O and execution-marker requirements in both Swift fixtures.
  Do not substitute the host compiler or declare success for a shim.
- Actual authorized local Xcode launch accepts --compare-toolchains together
  with --bundle-developer-dir. The same three explicit providers are compared
  for swiftc, clang and xcodebuild. The Xcode route also attempts version
  invocations of present bundled tools directly, separately from --find.
  Each observation is bounded; failures do not block the later launch.
  CI publishes only status/exit codes and provider-containment flags for the
  comparison; it does not publish the tool output or local paths.
- The macOS baseline compares its existing Xcode and Apple CLT directories;
  missing CLT is explicitly recorded and not installed. No global selection
  change, additional Apple download, or fallback from actual Xcode to an
  unrelated compiler is performed. This is XB17 maintenance, not a new stage.

Local regression tests cover missing and false-positive compiler paths,
explicit-provider fixture success, unrelated lookup results and path-free
summary, and missing native CLT. Guest and native execution of the new
comparison still depends on CI and an authorized existing bundle.

### XB17: remove the temporary sudo grant from WSL2 overlay preparation

On commit `4471262`, the ordinary WSL2 runtime log showed
`DSYEV_TWO_LEVEL_BINDING_OK` and `ORIGINAL_ACCELERATE_RESTORED` before
the separate root guard stopped with `sudo_policy_exit: 0` and
`sudo_policy_status: not_denied`. The raw policy output was not recorded,
so whether sudo listed a grant or a negated rule is unknown. The macOS
inventory and comparison succeeded; native Xcode could resolve swiftc,
clang and xcodebuild, while native Apple CLT did not supply xcodebuild.
The independent Darling guest compiler gate remained unsuccessful.
No Xcode launch with the temporary provider was established.

- WSL2 now creates the dedicated private-group account with an explicit
  deny-all sudo policy and validates the complete sudoers configuration.
  There is no temporary positive sudo grant in this WSL2 workflow. The
  candidate runs in prepare-only mode and writes a local manifest (schema 2)
  with the original digest, wrapper, stock alias, dynamic consumer and
  direct consumer. Preparation is not provider verification.
- The root-only disposable-runner orchestrator accepts a named denial or
  a successful policy listing containing only the deny-all rule. Positive
  grants, unknown policies, password-required/configuration errors, stale
  positive test rule or unexpected groups still fail closed. A second
  non-executing sudo policy query checks denial of the harmless id command.
  Only classified results are recorded. The deny rule stays in place for
  the lifetime of the disposable WSL2 instance, including manual launches.
- Root owns provider installation/restoration; the dynamic numerical
  tests for all three DSYEV names and direct two-level consumer both
  execute without privileges and without CI secrets. The original digest
  must match before and after activation; failed tests still restore it.
- The overlay-enabled actual launch also opts into the existing
  three-provider toolchain comparison and direct bundled compiler version
  invocations. The outer timeout allows these bounded probes to finish.
  Normal CI still does not transfer Xcode; manually select both
  transfer_xcode and probe_accelerate_overlay after the ordinary gate passes.
- No vImage ABI or implementation is claimed, no new stage is introduced.
  Local unit tests exercise denial-only listings, rejected mixed grants,
  secondary policy checks, dynamic markers, launch arguments and rollback.
  Actual WSL2 and Xcode execution remain subject to CI evidence.

### XB17: SceneKit libSystem tanpi blocker

Manual run [52970782875](https://github.com/shton13275-2/XcodeBridge/actions/runs/52970782875)
on `5740b78` completed all jobs, but actual Xcode 26.6 exited 134.
The loader identified `___tanpi`, referenced from SceneKit, expected in
`/usr/lib/libSystem.B.dylib`. The paired Accelerate tests passed and
restoration succeeded; direct bundled swiftc, clang and xcodebuild version
invocations returned 0. This was not a working GUI or successful compilation.
The independent Darling guest compiler CI remained failed.

The documented [Darwin tanpi ABI](https://manp.gs/mac/3/__tanpi) is
`double __tanpi(double)` (Mach-O symbol `___tanpi`), including signed
zeros for integer inputs and signed infinite poles at half-integers.
The pinned [Darling libm CMake source](https://github.com/darlinghq/darling/blob/589edfaa27/src/libm/CMakeLists.txt)
installs `/usr/lib/system/libsystem_m.dylib`; its Intel build includes
[ordinary tangent](https://github.com/darlinghq/darling/blob/589edfaa27/src/libm/Source/Intel/s_tan.S).
[FreeBSD msun tanpi](https://github.com/freebsd/freebsd-src/blob/main/lib/msun/src/s_tanpi.c)
was consulted for the mathematical approach (reduce modulo one, use a
small-angle kernel, handle special values); no upstream source was copied.
The original candidate uses an x86_64 extended-precision sine/cosine series
with exact argument reduction and reciprocal near a pole, avoiding calls
into the library being replaced. Only the required double ABI is added.

- The native fixture verifies signed zeros, infinities, NaN, exact quarter
  turns, large arguments, tiny/subnormal inputs, adjacent poles, existing
  tan/sqrt, 81 high-precision reference cases (four-ULP tolerance), and on
  Linux invalid/divide-by-zero flags. A local separate high-precision
  comparison sampled 4,998 finite non-pole inputs, maximum observed error
  1 ULP. This is not an exhaustive correctly-rounded guarantee, nor
  verification of all rounding modes or errno behavior.
- Native macOS x86_64 runs the same numerical fixture against the actual
  system `__tanpi` without loading the candidate. On WSL2 root verifies
  an ordinary user's prepared manifest before installation. Preparation
  also verifies that the actual libSystem reexports the expected original
  math library, preserves the original library version and hash, requires
  absence of the target export, and demands no undefined references in
  the candidate object. The temporary wrapper reexports the local stock
  alias and publishes the exact missing symbol. The test executable
  directly links libSystem, not the wrapper path.
- The existing disposable-only root orchestrator now applies the math
  provider and Accelerate overlays together, as separate transactions.
  It requires the same deny-all sudo guard, runs numeric tanpi and both
  DSYEV probes as the nonprivileged user, and restores both provider
  hashes even if any test or launch fails. No overlay binaries are
  uploaded; only JSON results are retained. Actual Xcode still requires
  both manual transfer and overlay opt-ins. No new XB stage.
- Local Python regression suite (44 tests) and workflow YAML/bash syntax
  passed. Mach-O linking, native macOS reference, WSL2 runtime, and
  actual Xcode launch after this change require new CI evidence.

### XB17: batch dependency triage and faster actual-launch path

Manual run [52978005292](https://github.com/shton13275-2/XcodeBridge/actions/runs/52978005292)
on `c41a678` completed all three jobs. Both overlays passed their
unprivileged probes and were restored; the deny-all sudo policy was verified.
The actual Xcode 26.6 process still exited 134, now reporting
`_CGColorConversionInfoIterateFunctionsWithCallbacks` in SceneKit,
expected in `/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics`.
Bundled swiftc, clang and xcodebuild version invocations each returned 0;
the xcrun shim still could not locate swiftc or clang (69). This is not
a working GUI or a compilation test. The encrypted archive was 3,635 MiB
and streamed into 11.3 GiB of extracted content in 5m27s in that run.

- Inventory now collects undefined x86_64 imports across the existing
  executable/framework/dylib scope with four concurrent metadata-only nm
  readers. Real image paths are deduplicated; alias ambiguity, unparsed
  lines, per-image inspection failures, weak versus strong references and
  consumer paths are recorded. Accelerate results reuse that census.
  Coverage does not imply plugins outside the existing scope or dynamically
  discovered imports have been enumerated.
- Comparison caches each Darling provider and its reexport closure.
  A symbol that is not observed in static metadata is a candidate, not
  proof of absence. Partial reexport traversal remains explicitly marked.
  Runtime lookup prioritizes the current CoreGraphics blocker, the
  previous libSystem/Accelerate blockers, then strong imports and consumer
  counts. It deduplicates requests, performs at most 20 batches of 64
  names with an eight-second timeout per invocation, and records remaining
  names as untested. It never calls private functions: dlsym availability
  is not an ABI check, two-level link check, or working implementation.
- Ordinary CI uploads stock lookup evidence as
  `xb17-batch-runtime.json`; the actual overlay transfer run performs
  lookup *after* the GUI attempt while both overlays are active, as the
  dedicated unprivileged account, and retains
  `xb17-batch-overlay-runtime.json`. Native macOS x86_64 independently
  looks up the precise CoreGraphics symbol without calling it.
- [Apple's public ColorConversionInfo documentation](https://developer.apple.com/documentation/coregraphics/cgcolorconversioninfo)
  describes color-space conversion objects but does not establish the
  private iterator's callback signatures or behavior. Public search did
  not establish a reliable ABI for this exact function. No guessed stub
  or no-op is added. Existing fail-loud vImage entries remain unimplemented;
  a resolved lookup for them must not be considered functional support.
  The five other observed Accelerate missing names
  (`cblas_strsv$NEWLAPACK`, `dgeev$NEWLAPACK`, `sgeqrf$NEWLAPACK`,
  `sgesvd$NEWLAPACK`, `sormqr$NEWLAPACK`) are weak imports in the
  observed inventory; their matching ABIs and numerical behavior still
  require verification before implementation.
- For explicit transfer + overlay launches, skip the duplicate pre-transfer
  overlay activation (the exact same guarded tests still execute immediately
  before the actual launch). Skip the optional native GUI and vImage
  observation work on transfer runs unless requested using
  `probe_native_lldb`; retain it in ordinary CI. The stock batch lookup
  is not repeated before an actual overlay run. Encrypted transfer,
  integrity checking, full bundle extraction, deny-all sudo, direct and
  dynamic numerical probes, and restoration remain required. No new stage
  or persistent provider installation. Full transfer is intentionally not
  trimmed until a safe complete runtime dependency closure is established.
- Local selected-workspace regression: 48 Python tests plus 3 standalone
  runtime probe tests passed; YAML and embedded bash syntax passed. The
  complete remote test suite, native reference, and actual runtime lookup
  await CI on this change. GUI launch has not yet succeeded.

### XB17: classify actual missing lookups and add float4 math

[CI run 52981972084](https://github.com/shton13275-2/XcodeBridge/actions/runs/52981972084)
on `a804656` passed all three jobs; five of six PR workflows passed.
The independent guest Swift check still failed because its xcrun/CLT
route has no working compiler. Both original overlay probes passed and
the stock providers were restored. No actual transfer/GUI launch was
run on that commit.

The downloaded [runtime artifact](https://github.com/shton13275-2/XcodeBridge/actions/runs/52981972084/artifacts/18337522404)
was verified against its listed SHA-256
`8a649a8f179d1f5118bf4c9e5844da21f384edd3639f4707dcacf611d89a3612`.
Its `xb17-batch-runtime.json` classifies 147 unresolved lookups in
**stock** Darling: 141 strong and 6 weak, not 147 confirmed GUI blockers.
There were also 321 resolved, 311 provider-open failures, and 11,125
untested by the budget. The 64,595 collected import pairs cover 408
x86_64 images; 202 unmapped pairs are separately recorded.

| Provider | Strong | Weak | Total |
| --- | ---: | ---: | ---: |
| CoreGraphics | 64 | 0 | 64 |
| Vision | 47 | 0 | 47 |
| libSystem | 14 | 1 | 15 |
| Metal | 12 | 0 | 12 |
| Accelerate | 3 | 5 | 8 |
| CoreText | 1 | 0 | 1 |
| Total | 141 | 6 | 147 |

- First-priority evidence is the actual loader's CoreGraphics failure plus
  the seven CoreGraphics imports of SceneKit/VFX. The five color iterator,
  matrix, TRC and transform names, and the two image-provider names, are
  strong imports. The current public
  [Darling Cocotron CGPrivateFailLoud.c](https://github.com/darlinghq/darling-cocotron/blob/master/CoreGraphics/CGPrivateFailLoud.c)
  blob `0ecdd9a841819aff6d514df441b00e2cb3309400` has aborting entries
  matching **59 of the 64** missing CoreGraphics names, including all seven
  SceneKit/VFX imports. The remaining names are CGPathGetTypeID and four
  CGRegion operations. A public CGPathGetTypeID signature alone does not
  guarantee CF type identity for the Onyx2D backing objects.
  [Cocotron CGColorConversionInfo.m](https://github.com/darlinghq/darling-cocotron/blob/master/CoreGraphics/CGColorConversionInfo.m)
  blob `b42d2e61f87b2d996d6e2901e559165deb1d9d9d` implements the public
  construction API, not the needed iterator callbacks.
  No guessed CoreGraphics ABI, abort alias or no-op is added.
- [Darling vImageVectorHalf.c](https://github.com/darlinghq/darling/blob/master/src/frameworks/Accelerate/vImage/src/vImageVectorHalf.c)
  blob `28e9186bd092986f19993574db815bfaed2c8ebf` matches the pinned
  upstream source and still aborts for both private vector-half calls.
  The private argument layout and semantics remain unknown; the native
  SceneKit call-shape observer now also gathers bounded register/operand
  class metadata for the five color functions. This evidence does not
  prove ABI and does not call them.
- Of the 15 libSystem names, the existing tanpi overlay addresses one;
  VFX strongly imports three additional float4 functions. The public
  [LLVM vector-function map](https://github.com/llvm/llvm-project/blob/main/llvm/include/llvm/Analysis/VecFuncs.def)
  blob `10161fa794dad7bdebdeedb5f9770936e496f8d4` and the declarations
  in [Zig's Darwin SIMD headers](https://github.com/ziglang/zig/blob/master/lib/libc/include/any-darwin-any/simd/math.h)
  blob `1265d365b50f9758e9fa2a3e8e0159bb27a16f6e` establish the ABI:
  two unary float4 calls for sine/cosine and a binary float4 call for
  power. An independent implementation invokes stock sinf/cosf/powf
  for each lane using non-lazy function-pointer bindings to the
  original math alias. The temporary provider refuses to override
  existing implementations; verifies all three stock scalar exports;
  checks the exact candidate undefined-symbol set; and reexports stock
  math with the original version/identity restoration guard.
  The existing direct libSystem consumer exercises all four candidate
  symbols in the same process and checks mixed lanes, negative angles,
  signed zero, fractional and negative exponents against scalar results
  (8 ULP tolerance). This is not exhaustive SIMD accuracy, exception flag,
  errno, performance or rounding-mode equivalence. Native x86_64 macOS
  uses the same probe with its system library, and WSL2 requires both
  numerical markers with Accelerate active before any actual launch.
- Provider-open failures were not classified as missing individual symbols:
  CoreRE 64, CoreDevice 64, RealityFoundation 64, ktrace 64, Geometry 41,
  MLAssetIO 10, libswiftSpatial 3, MLCompute 1. Bundled-library resolver
  context still needs examination. Vision, Metal and CoreText lookup
  failures are routed to later ABI/feature checks within XB17.
- Batch lookup now emits per-provider strong/weak and SceneKit/VFX counts;
  extends the ceiling to 256 batches but enforces a 90-second lookup
  deadline (maximum eight seconds per call), skips repeated calls to
  providers that failed to open, and explicitly records those untested
  rows rather than misclassifying them. On manual transfer+overlay runs
  lookup still follows the GUI attempt. No safety guard or transfer
  opt-in is relaxed. No new XB stage.
- Local regression: 50 Python tests and 3 standalone runtime tests,
  workflow YAML and embedded bash syntax passed. Local x86_64 C tests
  passed with the three new functions. Native macOS, Mach-O link and WSL2
  actual provider compatibility await CI; the GUI blocker remains open.


### XB17: SIMD native failure diagnostics

Native inventory run 52985851913 failed with exit 19 after compilation. The probe now reports every failing function, fixture, lane, and raw IEEE-754 input/result/reference bits using the existing puts import. The 8 ULP limit, signed-zero checks, ABI fixture and exit code remain unchanged. Root cause and native/WSL2 compatibility remain pending CI; no provider behavior is changed.


### XB17: native SIMD sine signed-zero contract

CI run 52992135674 on baa2ad2 reported exactly one mismatch: SIMD sin fixture 0 lane 1, input 0x80000000, actual 0x00000000, scalar reference 0x80000000. Match the observed native x86_64 SIMD sine zero behavior in the candidate and its reference fixture; scalar sinf, tanpi, cosine, power, the 8 ULP bound and signed-zero checks remain unchanged. Native and WSL2 regression results are pending; this is not a general claim about other architectures or OS versions.


### XB17 signed-zero regression verification (2027-01-01)

Run 52994349504, commit 6e64b51, passed inventory, compare and WSL2 runtime jobs. WSL2 job 164332892869 reported `XB17_SIMD_MATH_F4_NUMERICAL_OK`, `simd_math_probe: passed`, `math_probe_exit: 0`, direct and dynamic provider probes passed, and both provider overlays restored. Guest sudo policy remained denied. The report explicitly records `actual_launch_attempted: false`, `runtime_verified: false`, and `vimage_implemented: false`; this is compatibility-probe success, not actual Xcode GUI launch. Next priority remains verified ABI implementations and actual launch prerequisites, without adding XB18.


### XB17 startup evidence triage

The existing batch lookup JSON now includes startup_triage with per-genre counts and ranked findings, using the same bounded runtime lookup and import census. P0_historical_blocker requires both the exact observed loader failure from run 52978005292 and an unresolved lookup in the current report. Strong and weak imports remain candidates, provider-open failures and untested rows remain unknown, and resolved lookups prove availability only. No P1/P2/P3 assignment is made without actual launch-phase evidence. The current launch and complete dependency closure flags remain false. No extra provider calls, privileges, transfer or ABI assumptions are introduced. The next step is collecting fresh actual-launch evidence and a recursive loader closure; this initial implementation does not establish either. Regression tests cover the evidence boundaries; CI pending.


### XB17 require stock startup triage in WSL2

Run 53070108060 passed the WSL2 job but its log showed only copying the batch script, not executing it. The compare job already had a separate stock lookup step. Ordinary WSL2 CI now runs the same bounded lookup as xb16ci, validates a nonempty schema-1 triage report and matching finding counts, and copies the report into the existing WSL2 artifact. The Linux compare step also validates the report. Missing or malformed reports fail the respective job. Explicit transfer+overlay runs retain the existing deferred overlay lookup path. No actual Xcode execution or transfer is required for the new stock lookup; existing privilege and restoration guards are unchanged. CI verification pending.


### XB17 startup trace correlation

Reuse the existing recursive strong-load entry trace from XB16 comparison. Correlate each batch lookup consumer with observed trace images, report scope counts and unresolved trace edges, and split unknown results by runtime and static status. Outside-observed-trace does not mean optional: system transitive dependencies, alternative rpath contexts, dynamic loads and weak loads are not fully covered. A traced consumer does not establish eager symbol binding or GUI necessity. Historical P0 and existing priority labels are unchanged. No additional Xcode execution, lookup budget or privilege changes. CI pending.
