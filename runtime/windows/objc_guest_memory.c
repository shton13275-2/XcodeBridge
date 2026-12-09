#include "objc_guest_memory.h"

#include <stdlib.h>
#include <string.h>

#define XB9_OBJC_GUEST_MEMORY_COOKIE UINT64_C(0x5842394f424a474d)
#define XB9_OBJC_GUEST_MEMORY_PROTECTION_READ 1

static int xb9_guest_memory_space_valid(
    const xb9_objc_guest_memory_space *space) {
    return space != NULL &&
           space->owner_cookie == XB9_OBJC_GUEST_MEMORY_COOKIE &&
           space->region_count <= XB9_OBJC_GUEST_MEMORY_MAX_REGIONS &&
           space->sealed <= 1u;
}

/* Registration verifies the live Windows mapping as well as the recorded
 * Mach-O initial protection. This avoids accepting a freed, uncommitted, or
 * no-access host interval as a readable guest range. */
static int xb9_guest_memory_host_range_is_readable(
    uintptr_t host_base,
    size_t size) {
    uintptr_t cursor, end;

    if (host_base == 0u || size == 0u ||
        size > UINTPTR_MAX - host_base)
        return 0;
    cursor = host_base;
    end = host_base + size;

    while (cursor < end) {
        MEMORY_BASIC_INFORMATION information;
        DWORD protection;
        uintptr_t region_end;
        SIZE_T queried = VirtualQuery(
            (const void *)cursor, &information, sizeof(information));
        if (queried != sizeof(information) ||
            information.State != MEM_COMMIT ||
            (information.Protect & PAGE_GUARD) != 0u)
            return 0;

        protection = information.Protect & 0xffu;
        switch (protection) {
        case PAGE_READONLY:
        case PAGE_READWRITE:
        case PAGE_WRITECOPY:
        case PAGE_EXECUTE_READ:
        case PAGE_EXECUTE_READWRITE:
        case PAGE_EXECUTE_WRITECOPY:
            break;
        default:
            return 0;
        }

        if (information.RegionSize >
            UINTPTR_MAX - (uintptr_t)information.BaseAddress)
            return 0;
        region_end = (uintptr_t)information.BaseAddress +
                     (uintptr_t)information.RegionSize;
        if (region_end <= cursor) return 0;
        cursor = region_end < end ? region_end : end;
    }
    return 1;
}

void xb9_objc_guest_memory_space_init(
    xb9_objc_guest_memory_space *space) {
    if (space == NULL) return;
    memset(space, 0, sizeof(*space));
    space->owner_cookie = XB9_OBJC_GUEST_MEMORY_COOKIE;
}

static xb9_objc_guest_memory_status xb9_guest_memory_add_region_mutable(
    xb9_objc_guest_memory_space *space,
    uint64_t guest_base,
    uintptr_t host_base,
    size_t size) {
    uint64_t guest_size, guest_end;
    uintptr_t host_end;
    size_t index;

    if (!xb9_guest_memory_space_valid(space))
        return XB9_OBJC_GUEST_MEMORY_BAD_STATE;
    if (space->sealed != 0u)
        return XB9_OBJC_GUEST_MEMORY_ALREADY_SEALED;
    if (sizeof(uintptr_t) != sizeof(uint64_t))
        return XB9_OBJC_GUEST_MEMORY_INVALID_ARGUMENT;
    if (guest_base == 0u || host_base == 0u || size == 0u)
        return XB9_OBJC_GUEST_MEMORY_INVALID_ARGUMENT;
    if ((uint64_t)size > UINT64_MAX - guest_base ||
        size > UINTPTR_MAX - host_base)
        return XB9_OBJC_GUEST_MEMORY_ADDRESS_OVERFLOW;
    if (!xb9_guest_memory_host_range_is_readable(host_base, size))
        return XB9_OBJC_GUEST_MEMORY_UNREADABLE;

    guest_size = (uint64_t)size;
    guest_end = guest_base + guest_size;
    host_end = host_base + size;
    (void)host_end;

    for (index = 0u; index < space->region_count; ++index) {
        const xb9_objc_guest_memory_region *prior = &space->regions[index];
        uint64_t prior_end = prior->guest_base + (uint64_t)prior->size;
        if (guest_base < prior_end && prior->guest_base < guest_end)
            return XB9_OBJC_GUEST_MEMORY_REGION_OVERLAP;
    }

    if (space->region_count >= XB9_OBJC_GUEST_MEMORY_MAX_REGIONS)
        return XB9_OBJC_GUEST_MEMORY_CAPACITY_EXCEEDED;

    space->regions[space->region_count].guest_base = guest_base;
    space->regions[space->region_count].host_base = host_base;
    space->regions[space->region_count].size = size;
    ++space->region_count;
    return XB9_OBJC_GUEST_MEMORY_OK;
}

xb9_objc_guest_memory_status xb9_objc_guest_memory_space_add_region(
    xb9_objc_guest_memory_space *space,
    uint64_t guest_base,
    uintptr_t host_base,
    size_t size) {
    return xb9_guest_memory_add_region_mutable(
        space, guest_base, host_base, size);
}

xb9_objc_guest_memory_status xb9_objc_guest_memory_space_add_host_range(
    xb9_objc_guest_memory_space *space,
    const void *host_base,
    size_t size) {
    uintptr_t address = (uintptr_t)host_base;
    if (sizeof(uintptr_t) != sizeof(uint64_t))
        return XB9_OBJC_GUEST_MEMORY_INVALID_ARGUMENT;
    return xb9_guest_memory_add_region_mutable(
        space, (uint64_t)address, address, size);
}

static xb9_objc_guest_memory_status xb9_guest_memory_add_mapped_segment(
    xb9_objc_guest_memory_space *space,
    uint64_t minimum_vm_address,
    void *allocation,
    size_t allocation_size,
    uint64_t segment_vm_address,
    uint64_t segment_vm_size,
    int32_t initial_protection) {
    uint64_t allocation_offset;
    size_t mapped_size;
    uintptr_t host_base;
    xb9_objc_guest_memory_status status;

    if (allocation == NULL || segment_vm_size == 0u ||
        segment_vm_address < minimum_vm_address ||
        segment_vm_address > UINT64_MAX - segment_vm_size ||
        segment_vm_size > (uint64_t)SIZE_MAX)
        return XB9_OBJC_GUEST_MEMORY_MALFORMED_APPLICATION;

    allocation_offset = segment_vm_address - minimum_vm_address;
    if (allocation_offset > (uint64_t)SIZE_MAX ||
        allocation_offset > (uint64_t)allocation_size ||
        segment_vm_size > (uint64_t)allocation_size - allocation_offset ||
        allocation_offset > (uint64_t)UINTPTR_MAX - (uintptr_t)allocation)
        return XB9_OBJC_GUEST_MEMORY_MALFORMED_APPLICATION;

    if ((initial_protection & XB9_OBJC_GUEST_MEMORY_PROTECTION_READ) == 0)
        return XB9_OBJC_GUEST_MEMORY_OK;

    mapped_size = (size_t)segment_vm_size;
    host_base = (uintptr_t)allocation + (uintptr_t)allocation_offset;
    if (mapped_size > UINTPTR_MAX - host_base)
        return XB9_OBJC_GUEST_MEMORY_ADDRESS_OVERFLOW;

    status = xb9_guest_memory_add_region_mutable(
        space, segment_vm_address, host_base, mapped_size);
    if (status != XB9_OBJC_GUEST_MEMORY_OK) return status;

    /* A relocated pointer read from mapped Mach-O data contains this host
     * address. Add its identity alias unless mapping happened at the preferred
     * guest VM address already. */
    if ((uint64_t)host_base != segment_vm_address) {
        status = xb9_guest_memory_add_region_mutable(
            space, (uint64_t)host_base, host_base, mapped_size);
        if (status != XB9_OBJC_GUEST_MEMORY_OK) return status;
    }
    return XB9_OBJC_GUEST_MEMORY_OK;
}

static xb9_objc_guest_memory_status xb9_guest_memory_add_root_image(
    xb9_objc_guest_memory_space *space,
    const xb_macho_loaded_image *image) {
    size_t index;
    if (image == NULL || image->allocation == NULL ||
        image->allocation_size == 0u || image->segment_count == 0u ||
        image->segment_count > XB_MACHO_MAX_SEGMENTS)
        return XB9_OBJC_GUEST_MEMORY_MALFORMED_APPLICATION;

    for (index = 0u; index < image->segment_count; ++index) {
        const xb_macho_loaded_segment *segment = &image->segments[index];
        xb9_objc_guest_memory_status status =
            xb9_guest_memory_add_mapped_segment(
                space, image->minimum_vm_address,
                image->allocation, image->allocation_size,
                segment->vm_address, segment->vm_size,
                segment->initial_protection);
        if (status != XB9_OBJC_GUEST_MEMORY_OK) return status;
    }
    return XB9_OBJC_GUEST_MEMORY_OK;
}

static xb9_objc_guest_memory_status xb9_guest_memory_add_dylib_image(
    xb9_objc_guest_memory_space *space,
    const xb_macho_mapped_dylib *image) {
    size_t index;
    if (image == NULL || image->allocation == NULL ||
        image->allocation_size == 0u || image->segment_count == 0u ||
        image->segment_count > XB_MACHO_DYLIB_MAX_SEGMENTS)
        return XB9_OBJC_GUEST_MEMORY_MALFORMED_APPLICATION;

    for (index = 0u; index < image->segment_count; ++index) {
        const xb_macho_dylib_segment *segment = &image->segments[index];
        xb9_objc_guest_memory_status status =
            xb9_guest_memory_add_mapped_segment(
                space, image->minimum_vm_address,
                image->allocation, image->allocation_size,
                segment->vm_address, segment->vm_size,
                segment->initial_protection);
        if (status != XB9_OBJC_GUEST_MEMORY_OK) return status;
    }
    return XB9_OBJC_GUEST_MEMORY_OK;
}

xb9_objc_guest_memory_status xb9_objc_guest_memory_space_add_application(
    xb9_objc_guest_memory_space *space,
    const xb_macho_runtime_application_result *application) {
    xb9_objc_guest_memory_space staged;
    xb9_objc_guest_memory_status status;
    size_t original_region_count, index;

    if (!xb9_guest_memory_space_valid(space))
        return XB9_OBJC_GUEST_MEMORY_BAD_STATE;
    if (space->sealed != 0u)
        return XB9_OBJC_GUEST_MEMORY_ALREADY_SEALED;
    if (application == NULL)
        return XB9_OBJC_GUEST_MEMORY_INVALID_ARGUMENT;

    staged = *space;
    original_region_count = staged.region_count;
    status = xb9_guest_memory_add_root_image(&staged, &application->root_image);
    if (status != XB9_OBJC_GUEST_MEMORY_OK) return status;

    if (application->dylibs.image_count >
            XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES ||
        application->dylibs.transaction.image_count !=
            application->dylibs.image_count ||
        application->dylibs.transaction.status != XB_MACHO_RUNTIME_OK ||
        application->dylibs.transaction.bound_count !=
            application->dylibs.image_count)
        return XB9_OBJC_GUEST_MEMORY_MALFORMED_APPLICATION;

    for (index = 0u; index < application->dylibs.image_count; ++index) {
        const xb_macho_runtime_dependency_mapping_image *mapping =
            &application->dylibs.images[index];
        const xb_macho_runtime_image_result *transaction_image =
            &application->dylibs.transaction.images[index];
        if (mapping->discovery_image_index == 0u ||
            transaction_image->mapped == 0u ||
            transaction_image->bound == 0u ||
            transaction_image->last_lifecycle_state != XB_IMAGE_BOUND ||
            transaction_image->image_handle !=
                &mapping->runtime_image.mapped_image)
            return XB9_OBJC_GUEST_MEMORY_MALFORMED_APPLICATION;

        status = xb9_guest_memory_add_dylib_image(
            &staged, &mapping->runtime_image.mapped_image);
        if (status != XB9_OBJC_GUEST_MEMORY_OK) return status;
    }

    if (staged.region_count == original_region_count)
        return XB9_OBJC_GUEST_MEMORY_NO_READABLE_REGIONS;
    *space = staged;
    return XB9_OBJC_GUEST_MEMORY_OK;
}

static int xb9_guest_memory_region_compare(
    const void *left, const void *right) {
    const xb9_objc_guest_memory_region *a =
        (const xb9_objc_guest_memory_region *)left;
    const xb9_objc_guest_memory_region *b =
        (const xb9_objc_guest_memory_region *)right;
    if (a->guest_base < b->guest_base) return -1;
    if (a->guest_base > b->guest_base) return 1;
    return 0;
}

xb9_objc_guest_memory_status xb9_objc_guest_memory_space_seal(
    xb9_objc_guest_memory_space *space) {
    size_t index;
    if (!xb9_guest_memory_space_valid(space))
        return XB9_OBJC_GUEST_MEMORY_BAD_STATE;
    if (space->sealed != 0u)
        return XB9_OBJC_GUEST_MEMORY_ALREADY_SEALED;
    if (space->region_count == 0u)
        return XB9_OBJC_GUEST_MEMORY_NO_READABLE_REGIONS;

    qsort(space->regions, space->region_count,
          sizeof(space->regions[0]), xb9_guest_memory_region_compare);
    for (index = 1u; index < space->region_count; ++index) {
        const xb9_objc_guest_memory_region *prior =
            &space->regions[index - 1u];
        const xb9_objc_guest_memory_region *current =
            &space->regions[index];
        uint64_t prior_end =
            prior->guest_base + (uint64_t)prior->size;
        if (prior_end > current->guest_base)
            return XB9_OBJC_GUEST_MEMORY_REGION_OVERLAP;
    }
    space->sealed = 1u;
    return XB9_OBJC_GUEST_MEMORY_OK;
}

int xb9_objc_guest_memory_space_read(
    void *context,
    uint64_t guest_address,
    void *out_buffer,
    size_t size) {
    const xb9_objc_guest_memory_space *space =
        (const xb9_objc_guest_memory_space *)context;
    size_t low = 0u, high;
    const xb9_objc_guest_memory_region *region;
    uint64_t offset;
    uintptr_t host_address;

    if (!xb9_guest_memory_space_valid(space) || space->sealed == 0u ||
        out_buffer == NULL || size == 0u ||
        (uint64_t)size > UINT64_MAX - guest_address)
        return 0;

    high = space->region_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2u;
        if (space->regions[middle].guest_base <= guest_address)
            low = middle + 1u;
        else
            high = middle;
    }
    if (low == 0u) return 0;

    region = &space->regions[low - 1u];
    offset = guest_address - region->guest_base;
    if (offset > (uint64_t)region->size ||
        (uint64_t)size > (uint64_t)region->size - offset ||
        offset > (uint64_t)UINTPTR_MAX - (uintptr_t)region->host_base)
        return 0;
    host_address = region->host_base + (uintptr_t)offset;
    if (size > UINTPTR_MAX - host_address)
        return 0;

    memcpy(out_buffer, (const void *)host_address, size);
    return 1;
}

const char *xb9_objc_guest_memory_status_name(
    xb9_objc_guest_memory_status status) {
    switch (status) {
    case XB9_OBJC_GUEST_MEMORY_OK: return "ok";
    case XB9_OBJC_GUEST_MEMORY_INVALID_ARGUMENT: return "invalid_argument";
    case XB9_OBJC_GUEST_MEMORY_BAD_STATE: return "bad_state";
    case XB9_OBJC_GUEST_MEMORY_ALREADY_SEALED: return "already_sealed";
    case XB9_OBJC_GUEST_MEMORY_REGION_OVERLAP: return "region_overlap";
    case XB9_OBJC_GUEST_MEMORY_CAPACITY_EXCEEDED: return "capacity_exceeded";
    case XB9_OBJC_GUEST_MEMORY_ADDRESS_OVERFLOW: return "address_overflow";
    case XB9_OBJC_GUEST_MEMORY_MALFORMED_APPLICATION:
        return "malformed_application";
    case XB9_OBJC_GUEST_MEMORY_NO_READABLE_REGIONS:
        return "no_readable_regions";
    case XB9_OBJC_GUEST_MEMORY_UNREADABLE: return "unreadable";
    default: return "unknown";
    }
}
