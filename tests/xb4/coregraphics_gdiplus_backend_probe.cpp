#include <windows.h>
#include <gdiplus.h>

#include <cstdio>

#pragma comment(lib, "gdiplus.lib")

using namespace Gdiplus;

namespace {

bool expect_pixel(Bitmap& bitmap, INT x, INT y, BYTE red, BYTE green, BYTE blue, const char* label) {
    Color pixel;
    const Status status = bitmap.GetPixel(x, y, &pixel);
    if (status != Ok) {
        std::fprintf(stderr, "%s: GetPixel failed with GDI+ status %d\n", label, static_cast<int>(status));
        return false;
    }

    if (pixel.GetA() != 255 || pixel.GetR() != red || pixel.GetG() != green || pixel.GetB() != blue) {
        std::fprintf(
            stderr,
            "%s: expected ARGB(255,%u,%u,%u), got ARGB(%u,%u,%u,%u)\n",
            label,
            static_cast<unsigned>(red),
            static_cast<unsigned>(green),
            static_cast<unsigned>(blue),
            static_cast<unsigned>(pixel.GetA()),
            static_cast<unsigned>(pixel.GetR()),
            static_cast<unsigned>(pixel.GetG()),
            static_cast<unsigned>(pixel.GetB()));
        return false;
    }

    std::printf("%s=ARGB(%u,%u,%u,%u)\n",
                label,
                static_cast<unsigned>(pixel.GetA()),
                static_cast<unsigned>(pixel.GetR()),
                static_cast<unsigned>(pixel.GetG()),
                static_cast<unsigned>(pixel.GetB()));
    return true;
}

} // namespace

int main() {
    GdiplusStartupInput startup_input;
    ULONG_PTR gdiplus_token = 0;
    const Status startup_status = GdiplusStartup(&gdiplus_token, &startup_input, nullptr);
    if (startup_status != Ok) {
        std::fprintf(stderr, "GDI+ startup failed: %d\n", static_cast<int>(startup_status));
        return 1;
    }

    int result = 0;
    {
        Bitmap bitmap(96, 96, PixelFormat32bppARGB);
        if (bitmap.GetLastStatus() != Ok) {
            std::fprintf(stderr, "Bitmap creation failed: %d\n", static_cast<int>(bitmap.GetLastStatus()));
            result = 2;
        } else {
            Graphics graphics(&bitmap);
            if (graphics.GetLastStatus() != Ok) {
                std::fprintf(stderr, "Graphics creation failed: %d\n", static_cast<int>(graphics.GetLastStatus()));
                result = 3;
            } else {
                graphics.SetSmoothingMode(SmoothingModeNone);
                graphics.Clear(Color(255, 0, 0, 0));

                SolidBrush fill(Color(255, 40, 120, 200));
                if (graphics.FillRectangle(&fill, 8, 8, 24, 24) != Ok) {
                    std::fprintf(stderr, "FillRectangle failed\n");
                    result = 4;
                }

                if (result == 0 && !expect_pixel(bitmap, 16, 16, 40, 120, 200, "BITMAP_FILL")) {
                    result = 5;
                }

                // Exercise a 2D translation, the closest GDI+ primitive used here
                // as a backend candidate for a Core Graphics affine transform.
                if (result == 0) {
                    graphics.TranslateTransform(40.0f, 0.0f, MatrixOrderAppend);
                    SolidBrush transformed_fill(Color(255, 30, 180, 90));
                    if (graphics.FillRectangle(&transformed_fill, 2, 40, 12, 12) != Ok) {
                        std::fprintf(stderr, "Transformed FillRectangle failed\n");
                        result = 6;
                    } else if (!expect_pixel(bitmap, 46, 46, 30, 180, 90, "TRANSFORMED_FILL")) {
                        result = 7;
                    }
                }

                // Exercise path construction and stroking independently of the
                // bitmap fill and transform checks.
                if (result == 0) {
                    graphics.ResetTransform();
                    GraphicsPath path;
                    if (path.AddLine(PointF(8.0f, 80.0f), PointF(88.0f, 80.0f)) != Ok) {
                        std::fprintf(stderr, "GraphicsPath::AddLine failed\n");
                        result = 8;
                    } else {
                        Pen pen(Color(255, 220, 60, 40), 3.0f);
                        if (graphics.DrawPath(&pen, &path) != Ok) {
                            std::fprintf(stderr, "Graphics::DrawPath failed\n");
                            result = 9;
                        } else if (!expect_pixel(bitmap, 48, 80, 220, 60, 40, "STROKED_PATH")) {
                            result = 10;
                        }
                    }
                }
            }
        }
    }

    GdiplusShutdown(gdiplus_token);
    if (result == 0) {
        std::puts("GDI_PLUS_BACKEND_PROBE_OK");
    }
    return result;
}
