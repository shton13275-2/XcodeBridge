# XB7-2: Darling WSL2 command-line runtime probe

## Purpose

Use a deliberately small x86_64 Darwin command-line executable to test actual Mach-O execution through Darling. The probe does not attempt to start Xcode.

## Verified platform facts

The Darling project documents:
- 64-bit x86 Linux as the required host architecture;
- Linux kernel 5.0 or newer;
- WSL2 support; WSL1 is not supported;
- no Linux kernel module requirement in current Darling;
- the Darling shell identifies its emulated environment through `uname`;
- the Linux host filesystem is mounted inside Darling at `/Volumes/SystemRoot`.

References:
- https://docs.darlinghq.org/build-instructions.html
- https://docs.darlinghq.org/wsl-build.html
- https://docs.darlinghq.org/darling-shell.html

The Darling README documents command-line tool use and explicitly notes that the Xcode GUI itself does not run:
- https://github.com/darlinghq/darling

The official known-working list includes Xcode command-line tools:
- https://docs.darlinghq.org/known-working-software.html

## Probe design

1. A macOS CI runner compiles a tiny x86_64 Darwin executable with a 10.11 minimum deployment target.
2. CI verifies its Mach-O magic and architecture and publishes it as an artifact.
3. A Linux control confirms that the native Linux loader rejects the Mach-O fixture with `ENOEXEC`, while a Linux ELF control runs.
4. The local runtime harness checks for a supported Linux x86_64 host, kernel version, and installed `darling` command.
5. The harness runs `darling shell uname` and requires Darwin output. If the command times out after producing that output, the harness records the timeout and still attempts the fixture rather than treating the partial result as a complete command failure.
6. It places the fixture in a temporary host directory, accesses it through `/Volumes/SystemRoot`, and requires the exact success token and exit code 23.
7. Each Darling command has a 180-second timeout to allow for first-run prefix initialization.

## Automated actual-runtime test

The workflow has an Ubuntu 24.04 runtime job that:
- downloads the official Darling v0.1.20260608 Debian package archive;
- verifies the archive against the SHA-256 digest published by the GitHub Releases API;
- selects the minimal CLI runtime package closure from the archive rather than installing the GUI-containing meta-package;
- prints the selected package metadata before installation;
- executes the compiled Mach-O fixture through Darling with `DSERVER_LOG_LEVEL=debug`;
- collects host process, mount, FUSE-device, and Darling startup-log diagnostics even when the runtime probe fails;
- uploads the JSON observation and startup diagnostics when available.

Darling's debugging documentation identifies `dserver.log` under `${DARLING_PREFIX}/private/var/log/dserver.log` and documents `DSERVER_LOG_LEVEL` values including `debug`. The workflow checks the default user and root prefix locations after the probe. See https://docs.darlinghq.org/contributing/debugging.html.

## Latest hosted-run observation

Workflow run [47110404131](https://github.com/shton13275-2/XcodeBridge/actions/runs/47110404131) completed successfully on GitHub-hosted Ubuntu 24.04 x86_64 (kernel `7.0.0-1018-aws`). The official Darling package archive SHA-256 check passed, and the minimal CLI package closure installed successfully.

The runtime observation reported:
- `darling_uname`: `Darwin`;
- `darling_uname_command_timed_out`: `true`;
- Mach-O magic: `cffaedfe`;
- stdout: `XCODEBRIDGE_DARLING_PROBE_OK`;
- `success_token_seen`: `true`;
- fixture exit code: `23`, matching the expected exit code;
- probe status: `passed`.

The initial `darling shell uname` client command still did not terminate within 180 seconds, even though it emitted `Darwin`. The revised harness records this timeout but proceeds to execute the fixture. The fixture then produced the unique token and exact expected exit code. Therefore, this run demonstrates successful execution of this minimal x86_64 Darwin Mach-O CLI fixture through Darling on the tested GitHub-hosted Ubuntu runner, despite the separate `uname` client timeout.

Host diagnostics recorded `/dev/fuse` present and the root filesystem mounted as ext4. A `darlingserver` process remained during post-probe diagnostics and was terminated during runner cleanup. These facts do not establish the cause of the `uname` timeout.

This is an actual Darling runtime test on a GitHub-hosted Ubuntu Linux runner. It is not a WSL2 kernel test. The separate WSL2-specific host path remains available for manual execution.

## Running in WSL2

On an x86_64 WSL2 distribution with Darling installed, download the `xb7-darling-x86_64-macho-fixture` artifact from the workflow and place it in the WSL Linux filesystem. Run:

    python3 scripts/probe_darling.py --macho ./darling-cli-probe

Use the official Darling installation/build instructions for the selected Linux distribution. Keep the fixture in the WSL Linux filesystem rather than a Windows-mounted drive for this experiment.

## Result interpretation

- `passed`: Darling's shell identified as Darwin and executed this exact x86_64 Mach-O fixture with the expected output and exit code.
- `blocked_host`: host architecture, kernel, or WSL mode does not meet the documented requirements.
- `blocked_missing_darling`: Darling is not installed or not on PATH.
- `runtime_start_failed`: Darling could not be started, or timed out without producing confirmed Darwin output.
- `fixture_execution_timed_out`: the fixture command timed out; partial output is retained, but successful execution is not claimed without exit code 23.
- `runtime_not_ready`: Darling did not start a usable Darwin shell.
- `fixture_execution_failed`: the Mach-O command did not produce the expected result.

A passing probe demonstrates only this small command-line execution path on the tested host and Darling build. It does not demonstrate Xcode IDE startup, SDK compatibility, Swift compiler functionality, code signing, AppKit GUI behavior, or a complete Xcode build workflow.

## XB7-3: WSL2 host preflight diagnostics

The separate WSL2 host preflight is implemented in `scripts/inspect_wsl2_host.py`. It does not install software, modify the Darling prefix, or launch Darling. It creates and removes a temporary directory under the existing prefix directory (or its nearest existing parent) to test extended-attribute operations.

Run it from the WSL2 distribution, preferably with the Darling prefix on the WSL Linux filesystem:

    python3 scripts/inspect_wsl2_host.py > wsl2-host-preflight.json

The diagnostic honors the `DPREFIX` environment variable when set; otherwise it checks the default `~/.darling` location. Use `--prefix-root` to override both.

The JSON report records:
- Linux architecture, kernel release, WSL environment markers, and distro name;
- whether the `darling` executable is on PATH and the output of a short `darling --version` attempt;
- the mount/filesystem information for the prefix directory or nearest existing parent;
- whether `user.*` and `trusted.*` extended-attribute write/read/remove probes succeeded;
- whether `/dev/fuse` is present and is a character device.

A missing `/dev/fuse` is recorded as a warning, not treated as a proven blocker by this diagnostic. A `trusted.*` xattr permission error is reported as inconclusive, not as proof that the filesystem lacks support. Darling's documentation says its overlayfs upper filesystem must support creating `trusted.*` extended attributes and return valid `d_type` values from directory reads; it lists NFS, ZFS, and eCryptfs as unsupported cases. This script does not directly validate `d_type`, so that requirement remains an explicit untested item. See https://docs.darlinghq.org/common-issues.html.

If the report says `ready_for_macho_probe`, download the `xb7-darling-x86_64-macho-fixture` artifact from the successful workflow run above, copy the executable into the WSL Linux filesystem, and run the existing runtime harness:

    chmod +x ./darling-cli-probe
    python3 scripts/probe_darling.py --macho ./darling-cli-probe

A `ready_for_macho_probe` result is only a preflight result. The Mach-O probe must separately return `passed` to establish execution on that exact WSL2 host. Preserve both JSON reports when recording evidence. Do not describe the GitHub-hosted Ubuntu result as a WSL2 result.

The automated unit tests cover WSL2 marker detection, WSL1 non-classification, architecture/kernel blockers, and report structure. They do not emulate the WSL2 kernel, overlayfs behavior, or actual Darling execution.

## Evidence boundary

The Ubuntu runtime job validates the official package installation and actual command-line execution on that Linux runner. It does not establish that the same result has been reproduced under WSL2 until the local WSL2 probe is run. Darling's published known-working list includes Xcode command-line tools, but this fixture does not test those tools.

## XB7-3a: GitHub-hosted Windows WSL2 experiment

A separate diagnostic job runs on `windows-2025`. The current Windows 2025 runner image documents WSL version 2 software as installed, but that alone does not prove that a Linux distribution can boot under WSL2. GitHub documents nested virtualization as technically possible but unsupported and experimental on hosted runners. Therefore this job explicitly attempts to install or reuse Ubuntu, sets WSL's default version to 2, launches Ubuntu, and requires the Linux kernel release to identify itself as WSL2.

The job uploads `xb7-windows-wsl2-observation` even when the experiment fails. A successful workflow check alone is not proof of WSL2 availability: inspect `status` in the JSON artifact and require `passed`. A failure is recorded as an infrastructure limitation rather than evidence about Darling itself.

References:
- https://github.com/actions/runner-images/blob/main/images/windows/Windows2025-Readme.md
- https://docs.github.com/en/actions/concepts/runners/github-hosted-runners

This experiment currently verifies WSL2 and Ubuntu startup only. It does not yet install Darling or execute the Mach-O fixture inside WSL2. If the WSL2 kernel starts reliably, a subsequent change can add the Darling runtime attempt.

## XB7-3b: Darling runtime inside GitHub-hosted WSL2

After the Windows 2025 runner successfully boots Ubuntu under a confirmed WSL2 kernel, a dependent job now:
- downloads the same x86_64 Darwin Mach-O fixture artifact;
- runs inside that Ubuntu WSL2 distribution as root;
- installs only the CLI package closure from the pinned official Darling release;
- verifies the release archive SHA-256 before installation;
- runs the existing `scripts/probe_darling.py` harness against the Mach-O fixture;
- uploads the JSON result, installation/probe log, host diagnostics, and any discovered Darling server log.

The job is intentionally dependent on the WSL2 boot experiment. It is not considered a pass merely because Ubuntu starts: the probe JSON must report `probe.status = passed`, the success token must be present, and the fixture exit code must equal 23. A successful WSL2 result demonstrates this minimal CLI fixture only on the tested GitHub-hosted Windows/WSL2 image and pinned Darling package set.

The Windows runner's repository checkout and fixture are accessed through the WSL-mounted Windows drive, but the existing probe harness copies the executable into a temporary directory in the Linux filesystem before invoking Darling. This keeps the actual Darling fixture path off the Windows-mounted filesystem.

The job does not test Xcode.app, GUI rendering, SDK availability, signing, or full Swift/Xcode build workflows. GitHub-hosted nested virtualization remains an experimental infrastructure path, so failures must be interpreted from the uploaded logs and not generalized to user-managed WSL2 hosts.

The first hosted attempt reached WSL2 successfully but failed before the Darling install step because PowerShell could not reliably capture the output of `wslpath` from `wsl.exe` (the captured value was empty on the hosted Windows runner). The workflow now derives the workspace path from `GITHUB_WORKSPACE` and the drive letter, maps it to WSL's default `/mnt/<drive>/...` automount path, and verifies that the directory exists inside Ubuntu before generating the probe script. This avoids relying on the problematic cross-process path-output capture. The mapping assumes the default WSL drive automount location; the explicit directory check makes a non-default mount configuration fail early with a clear diagnostic.

The next hosted attempt exposed a separate job-isolation issue: GitHub-hosted jobs run on separate fresh Windows runners, so the Ubuntu distribution installed by `windows-wsl2-experiment` is not present in the dependent `darling-runtime-wsl2` job. The latter now independently checks for Ubuntu, installs it if absent, sets WSL version 2, boots the distro, and verifies the WSL2 kernel before checking the workspace mount and preparing the Darling script. This change is based on the observed `WSL_E_DISTRO_NOT_FOUND` error in run [47226092474](https://github.com/shton13275-2/XcodeBridge/actions/runs/47226092474). A new hosted run is still required to validate Darling execution inside WSL2.

The following run [47226726033](https://github.com/actions/runs/47226726033) got past the earlier distro-isolation issue only partially: the WSL2 setup step failed in PowerShell while cleaning NUL characters from `wsl.exe --list --quiet` output. The exact error was an overload conversion failure in `.Replace([char]0, "")`; the Darling installation and fixture execution steps were skipped. The workflow now uses PowerShell's `-replace "`0", ""` operator for both distro-list and kernel output normalization. This correction requires another CI run.


The next hosted attempt [47228777586](https://github.com/actions/runs/47228777586) confirmed that the WSL2 kernel booted, the official Darling release archive passed its SHA-256 check, and the minimal CLI packages installed. The independent Ubuntu 24.04 Darling runtime job also passed on the same workflow run. However, the WSL2-specific job failed before running the probe: Bash reported `set: pipefail\r: invalid option name`. The generated Bash script was encoded from a PowerShell here-string retaining Windows CRLF line endings, so Bash interpreted the carriage return as part of the option name. The workflow now normalizes the generated script from CRLF to LF before UTF-8/base64 encoding. This fixes the observed script-parsing error; actual Darling execution inside WSL2 remains unverified until a new hosted run passes the fixture marker and exit-code checks.


## Verified WSL2 Darling runtime result

Workflow run [47229406036](https://github.com/actions/runs/47229406036) completed successfully on the GitHub-hosted Windows 2025 runner. Its dependent WSL2 job booted Ubuntu and reported an x86_64 WSL2 kernel (`6.18.58.1-microsoft-standard-WSL2`), installed the pinned official Darling CLI package closure, and executed the Mach-O fixture through Darling.

The uploaded `xb7-darling-runtime-wsl2-observation` artifact contains the following runtime result:

- `host.wsl2_detected`: `true`;
- `host.supported_host`: `true`;
- `probe.darling_uname`: `Darwin`;
- `probe.macho_magic`: `cffaedfe`;
- `probe.stdout`: `XCODEBRIDGE_DARLING_PROBE_OK`;
- `probe.success_token_seen`: `true`;
- `probe.expected_exit_code`: `23`;
- `probe.fixture_exit_code`: `23`;
- `probe.status`: `passed`;
- the WSL2 runtime job and all its steps: `success`.

The separate `darling shell uname` client still timed out after emitting `Darwin`; the harness recorded `darling_uname_command_timed_out: true`. This did not prevent the fixture from completing with the required success token and exact exit code.

This is the first verified execution of this minimal x86_64 Darwin Mach-O CLI fixture through the pinned Darling release inside WSL2 on the tested GitHub-hosted Windows 2025 environment. It does not demonstrate Xcode.app startup, Xcode GUI rendering, SDK availability, Swift compiler support, code signing, AppKit behavior, or a complete Xcode build.
