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
install libarchive-tools (bsdtar) and independently review and obtain the MIT
licensed decoder at https://github.com/bitcoin-core/apple-sdk-tools/blob/master/extract_xcode.py.
The decoder is not bundled, downloaded or executed by CI. Current Xcode
archive compatibility with this decoder has not yet been verified.

    PYTHONPATH=src python3 -m xcodebridge.xcode_setup \
      --archive /path/to/Xcode.xip --sha256 EXPECTED_SHA256 \
      --extractor /path/to/extract_xcode.py --version 26.6 \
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
      --extractor /path/to/extract_xcode.py --output build/xb17/setup.json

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
independent evidence. The earlier app_launch preflight can also block the
attempt if any scanned Mach-O image fails parsing. Inspect the local JSON
for the first blocker. Do not upload private bundle contents or arbitrary
local launch logs; manually review any diagnostics before sharing.

## Validation

    PYTHONPATH=src python3 -m unittest discover -s tests -p test_xcode_setup.py -v

Tests use synthetic headers, fake archives, and mocked external commands.
They do not fetch, extract or execute Apple software. Real authenticated
download, real XIP extraction on WSL2 and actual Xcode execution remain
unverified. Python CI is triggered by the changed source and tests.
