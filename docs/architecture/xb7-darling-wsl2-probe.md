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

## Evidence boundary

The Ubuntu runtime job validates the official package installation and actual command-line execution on that Linux runner. It does not establish that the same result has been reproduced under WSL2 until the local WSL2 probe is run. Darling's published known-working list includes Xcode command-line tools, but this fixture does not test those tools.
