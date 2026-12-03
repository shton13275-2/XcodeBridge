#include <windows.h>
#include <cairo.h>
#include <cairo-win32.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#if !defined(CAIRO_HAS_WIN32_SURFACE) || !CAIRO_HAS_WIN32_SURFACE
#error "The selected Cairo build does not advertise Win32 surface support"
#endif

static bool expect_rgb(const uint8_t* pixels, int stride, int x, int y,
                       uint8_t red, uint8_t green, uint8_t blue,
                       const char* label) {
    const uint8_t* pixel = pixels + y * stride + x * 4;
    const uint8_t actual_blue = pixel[0];
    const uint8_t actual_green = pixel[1];
    const uint8_t actual_red = pixel[2];

    if (actual_red != red || actual_green != green || actual_blue != blue) {
        fprintf(stderr,
                "%s: expected RGB(%u,%u,%u), got RGB(%u,%u,%u)\n",
                label, (unsigned)red, (unsigned)green, (unsigned)blue,
                (unsigned)actual_red, (unsigned)actual_green, (unsigned)actual_blue);
        return false;
    }

    printf("%s=RGB(%u,%u,%u)\n", label,
           (unsigned)actual_red, (unsigned)actual_green, (unsigned)actual_blue);
    return true;
}

int main(void) {
    const int width = 96;
    const int height = 96;
    BITMAPINFO bitmap_info = {0};
    bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmap_info.bmiHeader.biWidth = width;
    bitmap_info.bmiHeader.biHeight = -height; /* top-down DIB */
    bitmap_info.bmiHeader.biPlanes = 1;
    bitmap_info.bmiHeader.biBitCount = 32;
    bitmap_info.bmiHeader.biCompression = BI_RGB;

    HDC memory_dc = CreateCompatibleDC(NULL);
    if (memory_dc == NULL) {
        fprintf(stderr, "CreateCompatibleDC failed: %lu\n", GetLastError());
        return 1;
    }

    void* dib_pixels = NULL;
    HBITMAP dib = CreateDIBSection(memory_dc, &bitmap_info, DIB_RGB_COLORS,
                                   &dib_pixels, NULL, 0);
    if (dib == NULL || dib_pixels == NULL) {
        fprintf(stderr, "CreateDIBSection failed: %lu\n", GetLastError());
        if (dib != NULL) DeleteObject(dib);
        DeleteDC(memory_dc);
        return 2;
    }

    HGDIOBJ previous_bitmap = SelectObject(memory_dc, dib);
    if (previous_bitmap == NULL || previous_bitmap == HGDI_ERROR) {
        fprintf(stderr, "SelectObject failed: %lu\n", GetLastError());
        DeleteObject(dib);
        DeleteDC(memory_dc);
        return 3;
    }

    cairo_surface_t* surface = cairo_win32_surface_create(memory_dc);
    cairo_status_t surface_status = cairo_surface_status(surface);
    if (surface_status != CAIRO_STATUS_SUCCESS) {
        fprintf(stderr, "Win32 surface creation failed: %s\n",
                cairo_status_to_string(surface_status));
        cairo_surface_destroy(surface);
        SelectObject(memory_dc, previous_bitmap);
        DeleteObject(dib);
        DeleteDC(memory_dc);
        return 4;
    }

    cairo_t* context = cairo_create(surface);
    if (cairo_status(context) != CAIRO_STATUS_SUCCESS) {
        fprintf(stderr, "Context creation failed: %s\n",
                cairo_status_to_string(cairo_status(context)));
        cairo_destroy(context);
        cairo_surface_destroy(surface);
        SelectObject(memory_dc, previous_bitmap);
        DeleteObject(dib);
        DeleteDC(memory_dc);
        return 5;
    }

    printf("CAIRO_VERSION=%s\n", cairo_version_string());
    puts("CAIRO_WIN32_SURFACE=HDC-backed DIB");

    cairo_set_antialias(context, CAIRO_ANTIALIAS_NONE);
    cairo_set_operator(context, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgb(context, 0.0, 0.0, 0.0);
    cairo_paint(context);

    cairo_set_source_rgb(context, 40.0 / 255.0, 120.0 / 255.0, 200.0 / 255.0);
    cairo_rectangle(context, 8.0, 8.0, 24.0, 24.0);
    cairo_fill(context);
    cairo_surface_flush(surface);
    bool ok = cairo_status(context) == CAIRO_STATUS_SUCCESS &&
              expect_rgb((const uint8_t*)dib_pixels, width * 4, 16, 16,
                         40, 120, 200, "HDC_BITMAP_FILL");

    cairo_translate(context, 40.0, 0.0);
    cairo_set_source_rgb(context, 30.0 / 255.0, 180.0 / 255.0, 90.0 / 255.0);
    cairo_rectangle(context, 2.0, 40.0, 12.0, 12.0);
    cairo_fill(context);
    cairo_surface_flush(surface);
    ok = ok && cairo_status(context) == CAIRO_STATUS_SUCCESS &&
         expect_rgb((const uint8_t*)dib_pixels, width * 4, 46, 46,
                    30, 180, 90, "HDC_TRANSFORMED_FILL");

    cairo_identity_matrix(context);
    cairo_set_source_rgb(context, 220.0 / 255.0, 60.0 / 255.0, 40.0 / 255.0);
    cairo_set_line_width(context, 3.0);
    cairo_move_to(context, 8.0, 80.0);
    cairo_line_to(context, 88.0, 80.0);
    cairo_stroke(context);
    cairo_surface_flush(surface);
    ok = ok && cairo_status(context) == CAIRO_STATUS_SUCCESS &&
         expect_rgb((const uint8_t*)dib_pixels, width * 4, 48, 80,
                    220, 60, 40, "HDC_STROKED_PATH");

    const cairo_status_t context_status = cairo_status(context);
    const cairo_status_t final_surface_status = cairo_surface_status(surface);
    if (context_status != CAIRO_STATUS_SUCCESS ||
        final_surface_status != CAIRO_STATUS_SUCCESS) {
        fprintf(stderr, "Cairo final status: context=%s surface=%s\n",
                cairo_status_to_string(context_status),
                cairo_status_to_string(final_surface_status));
        ok = false;
    }

    cairo_destroy(context);
    cairo_surface_destroy(surface);
    SelectObject(memory_dc, previous_bitmap);
    DeleteObject(dib);
    DeleteDC(memory_dc);

    if (!ok) return 6;
    puts("CAIRO_WIN32_HDC_PROBE_OK");
    return 0;
}
