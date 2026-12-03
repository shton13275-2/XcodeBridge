# XB4-2: CoreGraphics / Quartz compatibility probe

## Status

- Stage: GDI+, Cairo in-memory, Cairo Win32 HDC-backed DIB, and visible-HWND presentation probes passed CI. The HWND PR job emitted `CAIRO_WIN32_HWND_PROBE_OK` in run `47018711456`.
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

## Second backend candidate: Cairo

Probe: `tests/xb4/coregraphics_cairo_backend_probe.c`

The second experiment uses Cairo through the MSYS2 UCRT64 environment on a Windows x64 GitHub Actions runner. The workflow installs the UCRT64 GCC, Cairo, and pkgconf packages, reports the installed Cairo version, and checks that the installed Cairo headers advertise `CAIRO_HAS_WIN32_SURFACE`.

The source-level probe uses a Cairo ARGB32 image surface and verifies:

1. Solid rectangle fill and pixel readback.
2. A translated rectangle after a 2D coordinate transform.
3. A stroked line path.
4. Final Cairo context and surface status.

The probe prints `CAIRO_BACKEND_PROBE_OK` only when all assertions pass. It also prints `CAIRO_VERSION` and `CAIRO_HAS_WIN32_SURFACE=1` so the CI log records the selected library version and confirms that the package exposes the Win32 surface feature macro.

The in-memory probe draws to a Cairo image surface. Separate follow-ups now test a Cairo Win32 surface over an HDC-backed DIB and Cairo drawing during a real HWND WM_PAINT cycle; the visible-HWND probe is tracked independently below.

## GDI+ and Cairo: current comparison boundary

| Area | GDI+ candidate | Cairo candidate |
|---|---|---|
| Windows API availability | Native Windows GDI+ | Cairo package built with Win32 surface feature |
| In-memory raster surface | Tested | CI passed (run 47013906706) |
| Solid fills and pixel readback | Tested | CI passed (run 47013906706) |
| 2D translation | Tested | CI passed (run 47013906706) |
| Path stroke | Tested | CI passed (run 47013906706) |
| PDF output | Not tested in this probe | Cairo has a documented PDF surface API; not tested here |
| CoreGraphics API/ABI | Not implemented | Not implemented |

Cairo's documented feature set includes image, PDF, Win32, SVG, and other surface types, as well as paths and transformation matrices. Those capabilities make it a broader candidate for a future host-side rendering backend than this small probe demonstrates. It still does not implement Apple's CoreGraphics C ABI, type ownership rules, color-space semantics, Core Foundation integration, or macOS display/event/window services.

## Additional references

- Cairo 1.18.6 manual: https://www.cairographics.org/manual/
- Cairo Win32 surfaces: https://www.cairographics.org/manual/cairo-Win32-Surfaces.html
- Cairo transformations: https://www.cairographics.org/manual/cairo-Transformations.html
- MSYS2 Cairo UCRT64 package: https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-cairo
- MSYS2 GitHub Actions setup: https://github.com/msys2/setup-msys2

## Follow-up: real Cairo Win32 HDC surface

Probe: `tests/xb4/coregraphics_cairo_win32_hdc_probe.c`

The follow-up moves beyond Cairo's in-memory image surface. It creates a Windows memory device context (HDC), attaches a top-down 32-bit DIB section to that DC, and creates a Cairo surface with `cairo_win32_surface_create`. The probe then draws through that Cairo Win32 surface, flushes it, and checks the DIB section's pixel memory for:

1. Solid rectangle fill.
2. A translated rectangle.
3. A stroked line path.

The required success marker is `CAIRO_WIN32_HDC_PROBE_OK`. This is a real Cairo-to-Win32-HDC surface integration test, but it is still an off-screen memory DC backed by a DIB. It does not create a visible HWND, present frames to a desktop window, test input/event handling, or validate AppKit behavior.

The workflow job is `cairo-win32-hdc` in `.github/workflows/xb4-windows-api-probes.yml`. After correcting the shell continuation and adding explicit `-lgdi32` linkage, CI run `47017618701` completed successfully. Its HDC job emitted `CAIRO_WIN32_HDC_PROBE_OK` and recorded Cairo 1.18.6, the HDC-backed DIB surface, three expected RGB samples, and successful pixel readback.

### Updated boundary

| Capability | Evidence |
|---|---|
| Cairo in-memory image surface | CI probe passed (run 47013906706) |
| Cairo Win32 surface feature compiled into package | `CAIRO_HAS_WIN32_SURFACE=1` observed in CI |
| Cairo surface created over a Windows HDC | Passed in CI run 47017618701 |
| Pixel readback from HDC-backed DIB after Cairo drawing | Passed in CI run 47017618701 |
| Visible HWND presentation / desktop window | Not tested |
| CoreGraphics API/ABI compatibility | Not implemented or established |

Next after this probe: test a controlled HWND presentation path, then expand the symbol-level CoreGraphics requirements matrix for representative Xcode components. Keep window creation/presentation, event handling, and CoreGraphics API emulation as separate claims.


## Follow-up: visible Windows HWND presentation

Probe: `tests/xb4/coregraphics_cairo_win32_hwnd_probe.c`

This probe creates a real Win32 top-level window with `CreateWindowExW`, makes it visible with `ShowWindow`, and forces a paint cycle with `UpdateWindow`. During `WM_PAINT`, it obtains the paint DC through `BeginPaint`, creates a Cairo Win32 surface over that HDC, and draws a solid fill, a translated fill, and a stroked path. After the paint handler returns, the probe reads the corresponding client-area pixels through `GetDC` / `GetPixel`, checks that the HWND is visible, and requires a successful `WM_PAINT` invocation.

The required success marker is `CAIRO_WIN32_HWND_PROBE_OK`. The workflow job is `cairo-win32-hwnd`. This is a visible top-level HWND and a real paint-DC path, unlike the off-screen HDC/DIB test. The CI runner's ability to create and read back this window is what the test measures; it does not establish interactive desktop usability, user input/event semantics, DWM behavior, AppKit, or CoreGraphics compatibility. The first CI attempt (run `47018278446`, job `143953208229`) failed at compile time because MinGW's `IDC_ARROW` macro was typed as a narrow string while the code called `LoadCursorW`. Commit `e878303345e58e07ca2436bd4872f115bd8d6186` switches to the explicit Unicode resource identifier `MAKEINTRESOURCEW(32512)`. The corrected probe passed in push run `47018709161` and PR run `47018711456`. The PR job emitted `CAIRO_WIN32_HWND_PROBE_OK`; uploaded artifact ID: `15677658654`.

### Evidence boundary

| Capability | Evidence |
|---|---|
| Off-screen Cairo Win32 HDC surface | Passed in CI run 47017618701 |
| Real visible HWND creation and WM_PAINT path | Passed in CI run 47018711456; `CAIRO_WIN32_HWND_PROBE_OK` |
| Cairo drawing through the HWND paint HDC | Passed in CI run 47018711456 |
| Pixel readback from HWND client area | Passed in CI run 47018711456 |
| AppKit or CoreGraphics API/ABI compatibility | Not implemented or established |

A successful HWND probe will establish only that this tested Cairo drawing path can paint and read back pixels in a visible Win32 window on the CI runner. It will not establish a compatible macOS window server or Xcode GUI support.


The separate Win32 window-message dispatch probe is documented in [XB4 Window Message Probe](xb4-windowing-event-probe.md). It is not part of this Cairo drawing probe and has an independent CI result.
