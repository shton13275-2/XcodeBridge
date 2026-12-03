# XB4-2: CoreGraphics / Quartz compatibility probe

## Status

- Stage: Windows GDI+ backend-candidate probe compiled, linked, and ran successfully in CI run `47013282108` (job `143936314809`).
- Branch: `xb4/coregraphics-probes`
- Probe: `tests/xb4/coregraphics_gdiplus_backend_probe.cpp`
- Backend: Windows GDI+ (Windows SDK, `gdiplus.lib`).
- Result classification: `backend-candidate-probe`, not CoreGraphics API compatibility.

## Why this stage exists

Apple documents Core Graphics (Quartz 2D) as a low-level 2D drawing framework covering paths, transforms, color management, offscreen rendering, patterns, gradients/shadings, image creation and masking, and PDF creation/display/parsing. In macOS, the framework also exposes display, low-level input-event, and window-system services.

The currently reviewed Windows GNUstep toolchain provides Objective-C/Foundation-oriented components, but does not document an Apple CoreGraphics-compatible library. GNUstep GUI has separate drawing backends, including Windows/Win32 and Cairo. A GUI backend is not a CoreGraphics implementation and does not provide Apple's CoreGraphics ABI.

This first probe tests whether the native Windows GDI+ API can serve as a practical host-side raster/vector drawing primitive for a future, separately implemented compatibility shim. It deliberately does not define Apple-compatible headers or claim that CoreGraphics calls can be linked to GDI+.

## Probe coverage

The standalone probe initializes GDI+, creates a 96 x 96 32-bit ARGB bitmap, and verifies rendered pixels after:

1. Filling a rectangle with a solid color.
2. Applying a 2D translation and filling another rectangle.
3. Creating and stroking a line path.
4. Reading back pixel colors to verify that drawing operations had the expected effect.

The executable prints `GDI_PLUS_BACKEND_PROBE_OK` only after every pixel assertion succeeds.

## Candidate mapping (conceptual only)

| CoreGraphics concept | Windows GDI+ candidate | Current evidence |
|---|---|---|
| Bitmap-backed `CGContext` | `Bitmap` plus `Graphics` | Rectangle fill and pixel readback are under test |
| `CGPath` / `CGMutablePath` | `GraphicsPath` | Line path and stroke are under test |
| `CGAffineTransform` | `Matrix` / `Graphics::TranslateTransform` | Translation is under test |
| `CGColor` | `Color` and brushes/pens | Solid RGB colors are under test |
| `CGColorSpace` | GDI+ pixel format / color facilities | No color-space parity tested |
| `CGImage` | `Bitmap` / `Image` | Not yet tested |
| PDF contexts, patterns, shadings, image masks, CGLayer | No mapping asserted | Not tested |

These correspondences describe possible implementation building blocks only. They do not establish equivalent coordinate conventions, ownership rules, callback behavior, pixel layouts, color management, clipping semantics, blend modes, PDF behavior, or ABI.

## CI

- CI run `47013282108`: the Windows GDI+ job completed with `success`.
- Confirmed log output: `BITMAP_FILL=ARGB(255,40,120,200)`, `TRANSFORMED_FILL=ARGB(255,30,180,90)`, `STROKED_PATH=ARGB(255,220,60,40)`, and `GDI_PLUS_BACKEND_PROBE_OK`.
- This evidence applies only to the tested GDI+ operations on the Windows x64 runner; it is not CoreGraphics parity evidence.

Workflow: `.github/workflows/xb4-windows-api-probes.yml`

The `coregraphics-gdiplus` job uses the Windows x64 GitHub Actions runner and its initialized MSVC/Windows SDK environment. It compiles the probe with the native C++ compiler, links `gdiplus.lib`, runs the executable, and requires the `GDI_PLUS_BACKEND_PROBE_OK` marker.

The existing GNUstep and Swift Foundation jobs remain separate. A failure in one job must not be classified as a failure of another API family.

## Explicit non-goals and limits

- Does not include or redistribute Apple's CoreGraphics headers, binaries, SDKs, or private APIs.
- Does not implement the CoreGraphics C ABI or Apple's Objective-C/Swift bridging.
- Does not load, execute, or link Apple-built binaries.
- Does not test PDF contexts, color profiles/color conversion, gradients, patterns, clipping, compositing parity, image masks, CGLayer, display services, event services, or window services.
- Does not establish AppKit or Xcode GUI compatibility.
- GDI+ is a Windows drawing API with its own contracts; matching a few rendered pixels is not proof of Quartz 2D behavioral compatibility.

## References

- Apple Core Graphics overview: https://developer.apple.com/documentation/coregraphics
- Apple Quartz 2D Programming Guide: https://developer.apple.com/library/archive/documentation/GraphicsImaging/Conceptual/drawingwithquartz2d/Introduction/Introduction.html
- Apple CGContext: https://developer.apple.com/documentation/coregraphics/cgcontext
- Microsoft GDI+ overview: https://learn.microsoft.com/en-us/windows/win32/gdiplus/-gdiplus-gdi-start
- Microsoft GDI+ startup and lifetime requirements: https://learn.microsoft.com/en-us/windows/win32/api/gdiplusinit/nf-gdiplusinit-gdiplusstartup
- Microsoft GDI+ path operations: https://learn.microsoft.com/en-us/windows/win32/gdiplus/-gdiplus-paths-about
- GNUstep Windows toolchain: https://github.com/gnustep/tools-windows-msvc
- GNUstep GUI backend architecture: https://home.gnustep.org/resources/documentation/Developer/Gui/ProgrammingManual/AppKit/Introduction.html
