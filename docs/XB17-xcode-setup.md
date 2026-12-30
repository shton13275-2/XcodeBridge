# XB17: local Xcode acquisition and launch preparation

This stage connects the existing local app preflight/launch harness to a local
setup command. It does not change the CI policy: hosted CI transfers only
diagnostic metadata, never Xcode or Apple SDK artifacts. Actual archive
acquisition, extraction and launch are blocked in GitHub Actions. Use only
authorized local material and a normal unprivileged user.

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
