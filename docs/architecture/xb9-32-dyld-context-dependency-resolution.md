# XB9-32: dyld-context-aware static dependency matching

## Goal

Improve the static dependency graph by confirming path-based edges only when a dependency can be mapped to another explicitly supplied Mach-O image.

## Resolution behavior

- Exact install-name matches remain supported and are architecture checked.
- `@loader_path` is expanded lexically relative to the image that declares the dependency.
- `@rpath` is evaluated in recorded `LC_RPATH` order when the runpath is `@loader_path`-relative.
- A confirmed path match must identify exactly one supplied image with the same CPU type and subtype.
- Confirmed loader-path and runpath edges participate in dependency-cycle analysis.
- `@executable_path`, absolute runpath roots, system paths, and absent images are not guessed or opened.

## Safety and validation boundary

This is static path arithmetic over the explicit input set. It does not open dependency paths, follow symlinks, load libraries, invoke dyld, bind symbols, or execute code. A confirmed edge means only that a normalized candidate path matches a supplied image with a matching architecture; it does not prove that macOS dyld will load it.

Tests cover loader-relative matching, ordered runpath matching, unknown executable context, architecture checks, and the pre-existing exact-name/cycle behavior.