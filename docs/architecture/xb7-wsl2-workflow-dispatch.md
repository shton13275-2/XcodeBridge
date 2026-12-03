# XB7 WSL2 workflow dispatch entrypoint

The `.github/workflows/xb7-darling-wsl2-probe.yml` workflow is also present on the repository default branch (`main`) so GitHub exposes the manual **Run workflow** control.

## Running the experiment

1. Open the repository's Actions tab.
2. Select **XB7 Darling WSL2 probe fixture**.
3. Select **Run workflow**.
4. Choose `xb7/wsl2-host-validation` as the branch and start the run.

The default-branch copy is a dispatch entrypoint only. The selected branch contains the experiment implementation and its current diagnostics. The WSL2 runtime is considered successful only if the fixture harness reports the expected success marker and exit code 23.

## Evidence boundary

A successful WSL2 kernel boot is not proof that Darling runs inside WSL2. A successful Darling fixture proves only the tested command-line path on that runner; it does not establish Xcode IDE, SDK, Swift compiler, signing, or GUI compatibility.

The workflow has been added to `main` to make manual dispatch available. This change does not merge PR #26 or mark the WSL2 Darling runtime as validated.
