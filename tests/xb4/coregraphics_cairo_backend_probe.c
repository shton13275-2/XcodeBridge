#include <cairo.h>

#ifndef CAIRO_HAS_WIN32_SURFACE
#error "The selected Cairo build does not advertise Win32 surface support"
#endif

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

bool expect_pixel(cairo_surface_t* surface, int x, int y,
                  std::uint8_t red, std::uint8_t green, std::uint8_t blue,
                  const char* label) {
    cairo_surface_flush(surface);
    unsigned char* data = cairo_image_surface_get_data(surface);
    const int stride = cairo_image_surface_get_stride(surface);
    if (data == nullptr || stride <= 0) {
        std::fprintf(stderr, "%s: image surface data unavailable\n", label);
        return false;
    }

    std::uint32_t pixel = 0;
    std::memcpy(&pixel, data + y * stride + x * 4, sizeof(pixel));
    const auto alpha = static_cast<std::uint8_t>((pixel >> 24) & 0xff);
    const auto actual_red = static_cast<std::uint8_t>((pixel >> 16) & 0xff);
    const auto actual_green = static_cast<std::uint8_t>((pixel >> 8) & 0xff);
    const auto actual_blue = static_cast<std::uint8_t>(pixel & 0xff);

    if (alpha != 255 || actual_red != red || actual_green != green || actual_blue != blue) {
        std::fprintf(stderr,
                     "%s: expected ARGB(255,%u,%u,%u), got ARGB(%u,%u,%u,%u)\n",
                     label, static_cast<unsigned>(red), static_cast<unsigned>(green),
                     static_cast<unsigned>(blue), static_cast<unsigned>(alpha),
                     static_cast<unsigned>(actual_red), static_cast<unsigned>(actual_green),
                     static_cast<unsigned>(actual_blue));
        return false;
    }

    std::printf("%s=ARGB(%u,%u,%u,%u)\n", label,
                static_cast<unsigned>(alpha), static_cast<unsigned>(actual_red),
                static_cast<unsigned>(actual_green), static_cast<unsigned>(actual_blue));
    return true;
}

} // namespace

int main() {
    std::printf("CAIRO_VERSION=%s\n", cairo_version_string());

    cairo_surface_t* surface =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 96, 96);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        std::fprintf(stderr, "Image surface creation failed: %s\n",
                     cairo_status_to_string(cairo_surface_status(surface)));
        cairo_surface_destroy(surface);
        return 1;
    }

    cairo_t* context = cairo_create(surface);
    if (cairo_status(context) != CAIRO_STATUS_SUCCESS) {
        std::fprintf(stderr, "Context creation failed: %s\n",
                     cairo_status_to_string(cairo_status(context)));
        cairo_destroy(context);
        cairo_surface_destroy(surface);
        return 2;
    }

    cairo_set_antialias(context, CAIRO_ANTIALIAS_NONE);
    cairo_set_operator(context, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgb(context, 0.0, 0.0, 0.0);
    cairo_paint(context);

    cairo_set_source_rgb(context, 40.0 / 255.0, 120.0 / 255.0, 200.0 / 255.0);
    cairo_rectangle(context, 8.0, 8.0, 24.0, 24.0);
    cairo_fill(context);
    bool ok = cairo_status(context) == CAIRO_STATUS_SUCCESS &&
              expect_pixel(surface, 16, 16, 40, 120, 200, "BITMAP_FILL");

    cairo_translate(context, 40.0, 0.0);
    cairo_set_source_rgb(context, 30.0 / 255.0, 180.0 / 255.0, 90.0 / 255.0);
    cairo_rectangle(context, 2.0, 40.0, 12.0, 12.0);
    cairo_fill(context);
    ok = ok && cairo_status(context) == CAIRO_STATUS_SUCCESS &&
         expect_pixel(surface, 46, 46, 30, 180, 90, "TRANSFORMED_FILL");

    cairo_identity_matrix(context);
    cairo_set_source_rgb(context, 220.0 / 255.0, 60.0 / 255.0, 40.0 / 255.0);
    cairo_set_line_width(context, 3.0);
    cairo_move_to(context, 8.0, 80.0);
    cairo_line_to(context, 88.0, 80.0);
    cairo_stroke(context);
    ok = ok && cairo_status(context) == CAIRO_STATUS_SUCCESS &&
         expect_pixel(surface, 48, 80, 220, 60, 40, "STROKED_PATH");

    const cairo_status_t final_context_status = cairo_status(context);
    const cairo_status_t final_surface_status = cairo_surface_status(surface);
    if (final_context_status != CAIRO_STATUS_SUCCESS ||
        final_surface_status != CAIRO_STATUS_SUCCESS) {
        std::fprintf(stderr, "Cairo final status: context=%s surface=%s\n",
                     cairo_status_to_string(final_context_status),
                     cairo_status_to_string(final_surface_status));
        ok = false;
    }

    cairo_destroy(context);
    cairo_surface_destroy(surface);

    if (!ok) {
        return 3;
    }

    std::puts("CAIRO_BACKEND_PROBE_OK");
    return 0;
}
