# XB9-25: Mach-O dylib path candidate planning

## Goal

Add a bounded, deterministic path-candidate layer for dependency install names. This follows XB9-24's exact-name dependency inventory adapter and supplies the path expansion step needed before any real filesystem lookup.

## Supported forms

- Absolute POSIX paths and drive-rooted paths are returned as one direct candidate.
- \`@loader_path/<suffix>\` joins the suffix to the directory containing the image whose load command is being processed.
- \`@executable_path/<suffix>\` joins the suffix to the main executable's directory.
- \`@rpath/<suffix>\` joins the suffix to each caller-supplied \`LC_RPATH\` entry, preserving runpath order.
- An \`LC_RPATH\` entry may itself be absolute or use \`@loader_path\` / \`@executable_path\`.

The candidate records retain the source runpath index. Direct paths use \`UINT32_MAX\`.

## Safety and determinism

The API uses fixed-size caller-owned buffers and fixed local staging. It performs bounded string checks, does not allocate heap memory, and commits output only after all candidates have been validated and capacity has been checked. On failure, the output count is zero and the candidate array is unchanged.

## Scope boundary

This is lexical candidate generation, not full dyld path resolution. It does not normalize \`.\` or \`..\` segments, access the filesystem, select the first existing candidate, implement fallback search paths, parse \`LC_RPATH\` commands from a Mach-O file, load images, map memory, bind symbols, or execute initializers. Bare install names and unknown \`@\` tokens are reported as unsupported so a future search-policy layer can handle them explicitly.

## Validation

The MSVC probe checks loader-relative, executable-relative, ordered multi-runpath, absolute, unsupported, malformed, missing-context, no-runpath, and transactional-capacity cases. The Windows workflow compiles with \`/W4 /WX\` and executes the probe.
