# XB7-1: Windows native-loader boundary probe

## Goal

Establish a controlled baseline for Windows' native process loader using a minimal Darwin Mach-O executable and a Windows PE control executable. The test does not use an Xcode binary and does not attempt to launch Xcode.

## Experiment

1. A macOS GitHub Actions runner compiles a minimal C program into a native Darwin Mach-O executable and verifies its Mach-O magic with the host inspection tools.
2. A Windows GitHub Actions runner builds a trivial PE control executable and a small CreateProcessW observer.
3. The observer attempts to start the Darwin Mach-O file and the Windows PE control file.
4. The expected control result is that Windows rejects the Darwin Mach-O image with ERROR_BAD_EXE_FORMAT (193), while the PE control starts and exits with code 42.
5. The JSON observation is uploaded as a workflow artifact.

## What this proves

A passing run demonstrates the native Windows process-creation behavior for the exact tiny Darwin fixture and Windows runner used by CI. It verifies the test harness using a known-good PE control.

## What this does not prove

- It does not attempt to launch Xcode or inspect an actual Xcode.app.
- It does not test Darling, WSL2, a compatibility runtime, or a custom Mach-O loader.
- It does not establish whether a compatibility layer could support Xcode.
- It does not test Apple frameworks, dyld, code signing, services, GUI behavior, or Xcode project builds.
- A GitHub-hosted Windows runner result is not a measurement of every Windows version or user machine.

## Next XB7 milestones

Keep these outcomes separate: file identification, native process creation, compatibility-layer process creation, dynamic-loader initialization, required framework/service initialization, GUI startup, and a real development workflow. Do not label a later milestone successful based only on an earlier one.
