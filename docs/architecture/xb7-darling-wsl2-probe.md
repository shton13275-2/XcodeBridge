# XB7-2: Darling WSL2 command-line runtime probe

## Purpose

Prepare a controlled test that can be run in an environment where Darling is already installed. The probe uses a deliberately small x86_64 Mach-O command-line executable. It does not install Darling, modify system configuration, or attempt to start Xcode.

## Verified platform facts

The Darling project documents:
- 64-bit x86 Linux as the required host architecture;
- Linux kernel 5.0 or newer;
- WSL2 as supported; WSL1 is not currently working;
- a minimum of 4 GB RAM for building Darling;
- a Darling shell that reports the emulated environment through uname;
- the Linux host filesystem mounted inside Darling at /Volumes/SystemRoot.

References:
- https://docs.darlinghq.org/build-instructions.html
- https://docs.darlinghq.org/wsl-build.html
- https://docs.darlinghq.org/darling-shell.html

The Darling README documents installing Xcode and using its toolchain to compile and run a command-line program, but explicitly notes that the Xcode GUI itself does not run:
- https://github.com/darlinghq/darling

The official known-working list also includes Xcode command-line tools:
- https://docs.darlinghq.org/known-working-software.html

## Probe design

1. A macOS CI runner cross-compiles a tiny x86_64 Darwin executable with a 10.11 minimum deployment target. This avoids inheriting the runner's current macOS SDK deployment target as the test binary's minimum OS.
2. CI verifies its Mach-O magic and architecture and publishes it as an artifact.
3. A Linux CI control confirms that the native Linux loader rejects the Mach-O fixture with ENOEXEC, while a Linux ELF control runs.
4. scripts/probe_darling.py is the local runtime harness. It checks for a supported Linux x86_64 host, kernel version, and an installed darling command.
5. The harness first runs darling shell uname and requires the emulated result to identify as Darwin.
6. It then places the fixture in a temporary host directory, accesses it through Darling's documented /Volumes/SystemRoot mount, and requires both the exact success token and exit code 23.
7. Each Darling command has a 180-second timeout to allow for first-run prefix initialization on slower hosts.

## Running in WSL2

After installing and initializing Darling in an x86_64 WSL2 distribution, download the xb7-darling-x86_64-macho-fixture artifact from the XB7-2 workflow and place it in the WSL Linux filesystem. Run:

    python3 scripts/probe_darling.py --macho ./darling-cli-probe

The script does not install or build Darling automatically. Use the official Darling build instructions for the selected Linux distribution. Keep the fixture in the WSL Linux filesystem rather than a Windows-mounted drive for this experiment. Darling's WSL2 documentation says to follow the standard Linux build instructions.

## Result interpretation

- passed: Darling's shell identified as Darwin and executed this exact x86_64 Mach-O fixture with the expected output and exit code.
- blocked_host: host architecture, kernel, or WSL mode does not meet the documented requirements.
- blocked_missing_darling: the Darling runtime is not installed or not on PATH.
- runtime_not_ready: Darling did not start a usable Darwin shell.
- fixture_execution_failed: the Mach-O command did not produce the expected result.

A passing probe demonstrates only this small command-line execution path on the tested host and Darling build. It does not demonstrate Xcode IDE startup, SDK compatibility, Swift compiler functionality, code signing, AppKit GUI behavior, or a complete Xcode build workflow.

## CI boundary

GitHub-hosted CI builds the Mach-O fixture, verifies the Linux native-loader baseline, and unit-tests the harness. It does not claim to run Darling. A real Darling runtime result requires executing the published fixture on a machine with Darling installed, such as a configured WSL2 environment.
