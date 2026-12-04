# CI efficiency and validation policy

## Goals

Reduce unnecessary GitHub Actions queue time and repeated runner usage without weakening tests that apply to changed code.

## Workflow trigger policy

- Python unit tests run for pull requests that change Python source, Python tests, or the Python test workflow. Push validation remains enabled for `main` and `xb3/**`.
- Mach-O/LLVM cross-checks run for pull requests that change the parser source, comparison scripts, fixture inputs, related Python tests, or the cross-check workflow. Push validation remains enabled for `main` and `xb3/**`.
- XB4 event-propagation and input-to-view probes run for pull requests that change their own probe source or workflow. They can also be started manually with `workflow_dispatch`.
- The broad XB4 Windows API matrix runs for pull requests that change one of the APIs/probes it actually compiles, plus manual dispatch. It is not launched merely because an unrelated XB4 model probe or documentation file changed.
- The XB4 feature workflows no longer run both as branch pushes and pull-request checks for the same feature branch. The PR check is the validation gate; manual dispatch remains available for isolated branch checks.

## Concurrency

Workflows use a concurrency group based on workflow name and pull-request number (or ref for non-PR events), with `cancel-in-progress: true`. A newer commit therefore supersedes an older run for the same workflow and PR/ref instead of leaving stale runs queued or consuming runner time.

## Development batching

- Keep small, stage-specific tests close to each model implementation.
- Run broad regression suites when a change touches their inputs or before a meaningful integration boundary, rather than for documentation-only or unrelated model changes.
- Implement adjacent, independent sub-stages in one planned batch when their interfaces are stable; retain separate tests and explicit scope notes for each.
- Do not remove required assertions, weaken compiler warnings, or label a stage complete until its applicable CI jobs pass.

## Limitations

Path filters can cause a workflow to be skipped when a change does not touch its declared inputs. Changes to workflow configuration should be reviewed carefully and can be tested with manual dispatch. These optimizations reduce duplicate or irrelevant work; they do not make an individual compiler or toolchain installation intrinsically faster.


## XB7 Darling workflow concurrency

The Darling WSL2 probe uses a group key that includes the pull-request number (or the ref for non-PR runs): `xb7-darling-probe-${{ github.event.pull_request.number || github.ref }}`. Do not replace this with a constant group name: a repository-wide constant would let a run from one pull request cancel an unrelated pull request's Darling validation.
