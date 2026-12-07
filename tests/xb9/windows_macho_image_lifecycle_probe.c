#include "macho_image_lifecycle.h"

#include <stdio.h>
#include <string.h>

static int add_named(xb_image_lifecycle_registry *registry,
                     const char *name, uint32_t *index) {
    return xb_image_lifecycle_add_image(registry, name, index) ==
           XB_IMAGE_LIFECYCLE_OK;
}

static int advance_ok(xb_image_lifecycle_registry *registry,
                      uint32_t index, xb_image_lifecycle_state state) {
    return xb_image_lifecycle_advance(registry, index, state) ==
           XB_IMAGE_LIFECYCLE_OK;
}

int main(void) {
    xb_image_lifecycle_registry registry, cycle_registry;
    uint32_t core, library, app, a, b, c;
    char unterminated[XB_IMAGE_LIFECYCLE_NAME_CAPACITY];

    xb_image_lifecycle_registry_init(&registry);
    if (!add_named(&registry, "@rpath/Core", &core) ||
        !add_named(&registry, "@rpath/Library", &library) ||
        !add_named(&registry, "@rpath/App", &app))
        return 1;

    if (xb_image_lifecycle_add_dependency(&registry, library, core) !=
            XB_IMAGE_LIFECYCLE_OK ||
        xb_image_lifecycle_add_dependency(&registry, app, library) !=
            XB_IMAGE_LIFECYCLE_OK)
        return 2;
    if (xb_image_lifecycle_add_dependency(&registry, app, library) !=
            XB_IMAGE_LIFECYCLE_DUPLICATE_DEPENDENCY)
        return 3;

    if (!advance_ok(&registry, app, XB_IMAGE_VALIDATED))
        return 4;
    if (xb_image_lifecycle_advance(&registry, app, XB_IMAGE_MAPPED) !=
            XB_IMAGE_LIFECYCLE_DEPENDENCY_NOT_READY ||
        registry.images[app].state != XB_IMAGE_VALIDATED)
        return 5;
    if (xb_image_lifecycle_advance(&registry, core, XB_IMAGE_MAPPED) !=
            XB_IMAGE_LIFECYCLE_BAD_TRANSITION)
        return 6;

    if (!advance_ok(&registry, core, XB_IMAGE_VALIDATED) ||
        !advance_ok(&registry, core, XB_IMAGE_MAPPED) ||
        !advance_ok(&registry, core, XB_IMAGE_BOUND) ||
        !advance_ok(&registry, core, XB_IMAGE_INITIALIZED))
        return 7;
    if (!advance_ok(&registry, library, XB_IMAGE_VALIDATED) ||
        !advance_ok(&registry, library, XB_IMAGE_MAPPED) ||
        !advance_ok(&registry, library, XB_IMAGE_BOUND) ||
        !advance_ok(&registry, library, XB_IMAGE_INITIALIZED))
        return 8;
    if (!advance_ok(&registry, app, XB_IMAGE_MAPPED) ||
        !advance_ok(&registry, app, XB_IMAGE_BOUND) ||
        !advance_ok(&registry, app, XB_IMAGE_INITIALIZED))
        return 9;
    if (xb_image_lifecycle_advance(&registry, app, XB_IMAGE_INITIALIZED) !=
            XB_IMAGE_LIFECYCLE_BAD_TRANSITION)
        return 10;

    if (xb_image_lifecycle_add_image(&registry, "@rpath/Core", &a) !=
            XB_IMAGE_LIFECYCLE_DUPLICATE_IMAGE)
        return 11;
    if (xb_image_lifecycle_add_dependency(&registry, 99u, core) !=
            XB_IMAGE_LIFECYCLE_MALFORMED)
        return 12;

    memset(unterminated, 'X', sizeof(unterminated));
    if (xb_image_lifecycle_add_image(&registry, unterminated, &a) !=
            XB_IMAGE_LIFECYCLE_MALFORMED)
        return 13;

    xb_image_lifecycle_registry_init(&cycle_registry);
    if (!add_named(&cycle_registry, "A", &a) ||
        !add_named(&cycle_registry, "B", &b) ||
        !add_named(&cycle_registry, "C", &c))
        return 14;
    if (xb_image_lifecycle_add_dependency(&cycle_registry, a, b) !=
            XB_IMAGE_LIFECYCLE_OK ||
        xb_image_lifecycle_add_dependency(&cycle_registry, b, c) !=
            XB_IMAGE_LIFECYCLE_OK)
        return 15;
    if (xb_image_lifecycle_add_dependency(&cycle_registry, c, a) !=
            XB_IMAGE_LIFECYCLE_DEPENDENCY_CYCLE)
        return 16;
    if (xb_image_lifecycle_add_dependency(&cycle_registry, a, a) !=
            XB_IMAGE_LIFECYCLE_DEPENDENCY_CYCLE)
        return 17;

    puts("XB9_23_IMAGE_LIFECYCLE_OK");
    return 0;
}
