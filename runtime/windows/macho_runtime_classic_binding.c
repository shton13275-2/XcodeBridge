#define WIN32_LEAN_AND_MEAN
#include "macho_runtime_classic_binding.h"

#include <windows.h>

#include <string.h>

#include "macho_bind_apply.h"
#include "macho_bind_stream.h"
#include "macho_export_trie.h"
#include "macho_rebase_stream.h"
#include "macho_runtime_classic_rebase.h"

#define XB_MH_MAGIC_64 UINT32_C(0xFEEDFACF)
#define XB_MH_DYLIB UINT32_C(6)
#define XB_CPU_TYPE_X86_64 INT32_C(0x01000007)
#define XB_LC_SYMTAB UINT32_C(0x00000002)
#define XB_LC_DYLD_INFO UINT32_C(0x00000022)
#define XB_LC_DYLD_INFO_ONLY UINT32_C(0x80000022)
#define XB_LC_DYLD_EXPORTS_TRIE UINT32_C(0x80000033)
#define XB_N_STAB UINT8_C(0xE0)
#define XB_N_PEXT UINT8_C(0x10)
#define XB_N_TYPE UINT8_C(0x0E)
#define XB_N_EXT UINT8_C(0x01)
#define XB_N_SECT UINT8_C(0x0E)
#define XB_BIND_STREAM_LIMIT (1024u * 1024u)
#define XB_SYMBOL_TABLE_LIMIT 65536u

#pragma pack(push, 1)
typedef struct xb_bind_mach_header_64 {
    uint32_t magic;
    int32_t cpu_type;
    int32_t cpu_subtype;
    uint32_t file_type;
    uint32_t command_count;
    uint32_t command_bytes;
    uint32_t flags;
    uint32_t reserved;
} xb_bind_mach_header_64;

typedef struct xb_bind_load_command {
    uint32_t command;
    uint32_t command_size;
} xb_bind_load_command;

typedef struct xb_bind_symtab_command {
    uint32_t command;
    uint32_t command_size;
    uint32_t symbol_offset;
    uint32_t symbol_count;
    uint32_t string_offset;
    uint32_t string_size;
} xb_bind_symtab_command;

typedef struct xb_bind_dyld_info_command {
    uint32_t command;
    uint32_t command_size;
    uint32_t rebase_offset;
    uint32_t rebase_size;
    uint32_t bind_offset;
    uint32_t bind_size;
    uint32_t weak_bind_offset;
    uint32_t weak_bind_size;
    uint32_t lazy_bind_offset;
    uint32_t lazy_bind_size;
    uint32_t export_offset;
    uint32_t export_size;
} xb_bind_dyld_info_command;

typedef struct xb_bind_linkedit_data_command {
    uint32_t command;
    uint32_t command_size;
    uint32_t data_offset;
    uint32_t data_size;
} xb_bind_linkedit_data_command;

typedef struct xb_bind_nlist_64 {
    uint32_t string_index;
    uint8_t type;
    uint8_t section;
    uint16_t description;
    uint64_t value;
} xb_bind_nlist_64;
#pragma pack(pop)

typedef struct xb_bind_file_metadata {
    xb_bind_symtab_command symtab;
    xb_bind_dyld_info_command dyld_info;
    uint32_t export_trie_offset;
    uint32_t export_trie_size;
    int has_symtab;
    int has_dyld_info;
    int has_export_trie;
} xb_bind_file_metadata;

static int xb_bind_range(size_t size, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)size &&
           length <= (uint64_t)size - offset;
}

static int xb_bind_ranges_overlap(
    uint64_t left_offset, uint64_t left_size,
    uint64_t right_offset, uint64_t right_size) {
    if (left_size == 0u || right_size == 0u) return 0;
    return left_offset < right_offset + right_size &&
           right_offset < left_offset + left_size;
}
static int xb_bind_parse_file_metadata(
    const uint8_t *bytes,
    size_t size,
    xb_bind_file_metadata *metadata) {
    xb_bind_mach_header_64 header;
    size_t cursor, command_end;
    uint32_t i;

    if (bytes == NULL || metadata == NULL || size < sizeof(header))
        return 0;
    memset(metadata, 0, sizeof(*metadata));
    memcpy(&header, bytes, sizeof(header));
    if (header.magic != XB_MH_MAGIC_64 ||
        header.cpu_type != XB_CPU_TYPE_X86_64 ||
        header.file_type != XB_MH_DYLIB ||
        header.command_count == 0u ||
        header.command_count > 4096u ||
        header.reserved != 0u ||
        !xb_bind_range(size, sizeof(header), header.command_bytes))
        return 0;

    cursor = sizeof(header);
    command_end = cursor + (size_t)header.command_bytes;
    for (i = 0u; i < header.command_count; ++i) {
        xb_bind_load_command command;
        if (cursor > command_end ||
            command_end - cursor < sizeof(command))
            return 0;
        memcpy(&command, bytes + cursor, sizeof(command));
        if (command.command_size < sizeof(command) ||
            (command.command_size & 3u) != 0u ||
            command.command_size > command_end - cursor)
            return 0;

        if (command.command == XB_LC_SYMTAB) {
            uint64_t symbol_bytes;
            if (metadata->has_symtab ||
                command.command_size != sizeof(xb_bind_symtab_command))
                return 0;
            memcpy(&metadata->symtab, bytes + cursor,
                   sizeof(metadata->symtab));
            if (metadata->symtab.symbol_count > XB_SYMBOL_TABLE_LIMIT)
                return 0;
            symbol_bytes =
                (uint64_t)metadata->symtab.symbol_count *
                (uint64_t)sizeof(xb_bind_nlist_64);
            if (!xb_bind_range(size, metadata->symtab.symbol_offset,
                               symbol_bytes) ||
                !xb_bind_range(size, metadata->symtab.string_offset,
                               metadata->symtab.string_size))
                return 0;
            if (metadata->symtab.symbol_count != 0u &&
                metadata->symtab.string_size == 0u)
                return 0;
            metadata->has_symtab = 1;
        } else if (command.command == XB_LC_DYLD_INFO ||
                   command.command == XB_LC_DYLD_INFO_ONLY) {
            const xb_bind_dyld_info_command *info;
            if (metadata->has_dyld_info ||
                command.command_size != sizeof(xb_bind_dyld_info_command))
                return 0;
            memcpy(&metadata->dyld_info, bytes + cursor,
                   sizeof(metadata->dyld_info));
            info = &metadata->dyld_info;
            /*
             * This stage deliberately handles only the regular classic bind
             * stream. Other dyld operations must not be silently skipped.
             */
            if (info->rebase_size > XB_REBASE_STREAM_LIMIT ||
                info->weak_bind_size != 0u ||
                info->lazy_bind_size != 0u ||
                info->bind_size > XB_BIND_STREAM_LIMIT ||
                !xb_bind_range(size, info->rebase_offset,
                               info->rebase_size) ||
                !xb_bind_range(size, info->bind_offset, info->bind_size))
                return 0;
            if (info->export_size != 0u) {
                if (metadata->has_export_trie ||
                    info->export_size > XB_EXPORT_TRIE_MAX_BYTES ||
                    info->export_offset == 0u ||
                    !xb_bind_range(size, info->export_offset,
                                   info->export_size))
                    return 0;
                metadata->has_export_trie = 1;
                metadata->export_trie_offset = info->export_offset;
                metadata->export_trie_size = info->export_size;
            }
            metadata->has_dyld_info = 1;
        } else if (command.command == XB_LC_DYLD_EXPORTS_TRIE) {
            xb_bind_linkedit_data_command exports_command;
            if (metadata->has_export_trie ||
                command.command_size != sizeof(exports_command))
                return 0;
            memcpy(&exports_command, bytes + cursor,
                   sizeof(exports_command));
            if (exports_command.data_size == 0u ||
                exports_command.data_size > XB_EXPORT_TRIE_MAX_BYTES ||
                exports_command.data_offset == 0u ||
                !xb_bind_range(size, exports_command.data_offset,
                               exports_command.data_size))
                return 0;
            metadata->has_export_trie = 1;
            metadata->export_trie_offset = exports_command.data_offset;
            metadata->export_trie_size = exports_command.data_size;
        }
        cursor += command.command_size;
    }
    if (cursor != command_end) return 0;
    if (metadata->has_symtab &&
        ((metadata->symtab.symbol_count != 0u &&
          metadata->symtab.symbol_offset < command_end) ||
         (metadata->symtab.string_size != 0u &&
          metadata->symtab.string_offset < command_end)))
        return 0;
    if (metadata->has_dyld_info &&
        metadata->dyld_info.rebase_size != 0u &&
        (metadata->dyld_info.rebase_offset < command_end ||
         metadata->dyld_info.rebase_offset == 0u))
        return 0;
    if (metadata->has_dyld_info &&
        metadata->dyld_info.bind_size != 0u &&
        (metadata->dyld_info.bind_offset < command_end ||
         metadata->dyld_info.bind_offset == 0u))
        return 0;
    if (metadata->has_export_trie &&
        (metadata->export_trie_offset < command_end ||
         metadata->export_trie_size == 0u))
        return 0;
    if (metadata->has_symtab) {
        uint64_t symbol_bytes =
            (uint64_t)metadata->symtab.symbol_count *
            (uint64_t)sizeof(xb_bind_nlist_64);
        if (xb_bind_ranges_overlap(
                metadata->symtab.symbol_offset, symbol_bytes,
                metadata->symtab.string_offset,
                metadata->symtab.string_size))
            return 0;
        if (metadata->has_dyld_info &&
            xb_bind_ranges_overlap(
                metadata->symtab.symbol_offset, symbol_bytes,
                metadata->dyld_info.bind_offset,
                metadata->dyld_info.bind_size))
            return 0;
        if (metadata->has_dyld_info &&
            (xb_bind_ranges_overlap(
                 metadata->symtab.symbol_offset, symbol_bytes,
                 metadata->dyld_info.rebase_offset,
                 metadata->dyld_info.rebase_size) ||
             xb_bind_ranges_overlap(
                 metadata->symtab.string_offset,
                 metadata->symtab.string_size,
                 metadata->dyld_info.rebase_offset,
                 metadata->dyld_info.rebase_size) ||
             xb_bind_ranges_overlap(
                 metadata->symtab.string_offset,
                 metadata->symtab.string_size,
                 metadata->dyld_info.bind_offset,
                 metadata->dyld_info.bind_size)))
            return 0;
        if (metadata->has_export_trie &&
            (xb_bind_ranges_overlap(
                 metadata->symtab.symbol_offset, symbol_bytes,
                 metadata->export_trie_offset,
                 metadata->export_trie_size) ||
             xb_bind_ranges_overlap(
                 metadata->symtab.string_offset,
                 metadata->symtab.string_size,
                 metadata->export_trie_offset,
                 metadata->export_trie_size)))
            return 0;
    }
    if (metadata->has_dyld_info &&
        (xb_bind_ranges_overlap(
             metadata->dyld_info.rebase_offset,
             metadata->dyld_info.rebase_size,
             metadata->dyld_info.bind_offset,
             metadata->dyld_info.bind_size) ||
         (metadata->has_export_trie &&
          (xb_bind_ranges_overlap(
               metadata->dyld_info.bind_offset,
               metadata->dyld_info.bind_size,
               metadata->export_trie_offset,
               metadata->export_trie_size) ||
           xb_bind_ranges_overlap(
               metadata->dyld_info.rebase_offset,
               metadata->dyld_info.rebase_size,
               metadata->export_trie_offset,
               metadata->export_trie_size)))))
        return 0;
    return 1;
}

static int xb_bind_find_context_image(
    const xb_macho_classic_binding_context *context,
    uint32_t discovery_image_index,
    const xb_macho_classic_binding_image **out_image) {
    size_t i;
    if (context == NULL || out_image == NULL ||
        (context->image_count != 0u && context->images == NULL))
        return 0;
    for (i = 0u; i < context->image_count; ++i) {
        if (context->images[i].discovery_image_index ==
            discovery_image_index) {
            *out_image = &context->images[i];
            return context->images[i].discovery_image != NULL &&
                   context->images[i].runtime_image != NULL;
        }
    }
    return 0;
}

/*
 * Return 1 for a usable export, 0 when the name is absent, and -1 when the
 * symbol table is malformed or contains ambiguous definitions.
 */
static int xb_bind_find_export_trie(
    const xb_macho_dylib_runtime_image *runtime_image,
    const xb_bind_file_metadata *metadata,
    const char *requested_name,
    uint64_t *out_address) {
    uint64_t image_offset, vm_address;
    xb_export_trie_status status;
    void *host_address;

    if (runtime_image == NULL || metadata == NULL ||
        requested_name == NULL || out_address == NULL ||
        !metadata->has_export_trie)
        return 0;
    status = xb_macho_export_trie_lookup(
        (const uint8_t *)runtime_image->file_bytes +
            metadata->export_trie_offset,
        metadata->export_trie_size, requested_name, &image_offset);
    if (status == XB_EXPORT_TRIE_NOT_FOUND) return 0;
    if (status != XB_EXPORT_TRIE_OK ||
        image_offset > UINT64_MAX -
            runtime_image->mapped_image.minimum_vm_address)
        return -1;
    vm_address = runtime_image->mapped_image.minimum_vm_address +
                 image_offset;
    host_address = xb_macho_dylib_vm_address_to_host(
        &runtime_image->mapped_image, vm_address);
    if (host_address == NULL) return -1;
    *out_address = (uint64_t)(uintptr_t)host_address;
    return 1;
}

/*
 * Return 1 for a usable export, 0 when absent, and -1 when malformed or
 * ambiguous. LC_SYMTAB is preferred when it contains the requested symbol;
 * otherwise the bounded regular-export trie is used.
 */
int xb_macho_find_runtime_export(
    const xb_macho_dylib_runtime_image *runtime_image,
    const char *requested_name,
    uint64_t *out_address) {
    xb_bind_file_metadata metadata;
    const uint8_t *bytes;
    size_t size;
    uint32_t i;
    int found = 0;
    uint64_t found_address = 0u;

    if (runtime_image == NULL || requested_name == NULL ||
        out_address == NULL || runtime_image->file_bytes == NULL ||
        runtime_image->mapped_image.allocation == NULL)
        return -1;
    bytes = runtime_image->file_bytes;
    size = runtime_image->file_size;
    if (!xb_bind_parse_file_metadata(bytes, size, &metadata))
        return -1;

    if (metadata.has_symtab) {
        for (i = 0u; i < metadata.symtab.symbol_count; ++i) {
            xb_bind_nlist_64 symbol;
            const char *name;
            const char *terminator;
            size_t remaining;
            void *host_address;

            memcpy(&symbol,
                   bytes + metadata.symtab.symbol_offset +
                       (size_t)i * sizeof(symbol),
                   sizeof(symbol));
            if ((symbol.type & XB_N_STAB) != 0u ||
                (symbol.type & XB_N_EXT) == 0u ||
                (symbol.type & XB_N_PEXT) != 0u ||
                (symbol.type & XB_N_TYPE) != XB_N_SECT)
                continue;
            if (symbol.section == 0u ||
                symbol.string_index >= metadata.symtab.string_size)
                return -1;
            name = (const char *)(bytes + metadata.symtab.string_offset +
                                  symbol.string_index);
            remaining = (size_t)metadata.symtab.string_size -
                        (size_t)symbol.string_index;
            terminator = (const char *)memchr(name, 0, remaining);
            if (terminator == NULL ||
                (size_t)(terminator - name) >= XB_BIND_SYMBOL_CAPACITY)
                return -1;
            if (strcmp(name, requested_name) != 0) continue;

            host_address = xb_macho_dylib_vm_address_to_host(
                &runtime_image->mapped_image, symbol.value);
            if (host_address == NULL) return -1;
            if (found && found_address !=
                    (uint64_t)(uintptr_t)host_address)
                return -1;
            found = 1;
            found_address = (uint64_t)(uintptr_t)host_address;
        }
    }

    if (found) {
        *out_address = found_address;
        return 1;
    }
    return xb_bind_find_export_trie(
        runtime_image, &metadata, requested_name, out_address);
}
static int xb_bind_apply_to_mapped_image(
    xb_macho_dylib_runtime_image *runtime_image,
    const xb_bind_intent *intents,
    const uint64_t *resolved_addresses,
    size_t intent_count) {
    xb_bind_segment segments[XB_BIND_APPLY_MAX_SEGMENTS];
    DWORD old_protections[XB_BIND_APPLY_MAX_SEGMENTS];
    size_t i, protected_count = 0u;
    xb_bind_apply_status apply_status;
    int restore_ok = 1;

    if (runtime_image == NULL ||
        runtime_image->mapped_image.allocation == NULL ||
        runtime_image->mapped_image.segment_count == 0u ||
        runtime_image->mapped_image.segment_count >
            XB_BIND_APPLY_MAX_SEGMENTS)
        return 0;

    memset(segments, 0, sizeof(segments));
    memset(old_protections, 0, sizeof(old_protections));
    for (i = 0u; i < runtime_image->mapped_image.segment_count; ++i) {
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[i];
        uint64_t offset = segment->vm_address -
            runtime_image->mapped_image.minimum_vm_address;
        if (offset > runtime_image->mapped_image.allocation_size ||
            segment->vm_size >
                (uint64_t)runtime_image->mapped_image.allocation_size - offset)
            return 0;
        segments[i].image_offset = offset;
        segments[i].size = segment->vm_size;
    }

    /*
     * Temporarily make each segment writable but non-executable. The bind
     * helper validates and stages the entire batch before its first write.
     */
    for (i = 0u; i < runtime_image->mapped_image.segment_count; ++i) {
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[i];
        uint8_t *address = (uint8_t *)runtime_image->mapped_image.allocation +
            (size_t)segments[i].image_offset;
        if (!VirtualProtect(address, (SIZE_T)segment->vm_size,
                            PAGE_READWRITE, &old_protections[i]))
            break;
        ++protected_count;
    }

    if (protected_count != runtime_image->mapped_image.segment_count) {
        while (protected_count > 0u) {
            DWORD ignored;
            size_t index = --protected_count;
            const xb_macho_dylib_segment *segment =
                &runtime_image->mapped_image.segments[index];
            uint8_t *address =
                (uint8_t *)runtime_image->mapped_image.allocation +
                (size_t)segments[index].image_offset;
            if (!VirtualProtect(address, (SIZE_T)segment->vm_size,
                                old_protections[index], &ignored))
                restore_ok = 0;
        }
        return 0;
    }

    apply_status = xb_macho_apply_bind_batch(
        (uint8_t *)runtime_image->mapped_image.allocation,
        runtime_image->mapped_image.allocation_size,
        segments, runtime_image->mapped_image.segment_count,
        intents, resolved_addresses, intent_count);

    for (i = runtime_image->mapped_image.segment_count; i > 0u; --i) {
        DWORD ignored;
        size_t index = i - 1u;
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[index];
        uint8_t *address =
            (uint8_t *)runtime_image->mapped_image.allocation +
            (size_t)segments[index].image_offset;
        if (!VirtualProtect(address, (SIZE_T)segment->vm_size,
                            old_protections[index], &ignored))
            restore_ok = 0;
    }

    if (apply_status != XB_BIND_APPLY_OK || !restore_ok)
        return 0;
    return FlushInstructionCache(
        GetCurrentProcess(), runtime_image->mapped_image.allocation,
        runtime_image->mapped_image.allocation_size) != 0;
}

int xb_macho_bind_classic_runtime_image(
    void *operation_context,
    uint32_t image_index,
    const xb_macho_runtime_image_spec *spec,
    void *image_handle) {
    const xb_macho_classic_binding_context *context =
        (const xb_macho_classic_binding_context *)operation_context;
    const xb_macho_classic_binding_image *current;
    xb_macho_dylib_runtime_image *runtime_image;
    xb_bind_file_metadata metadata;
    xb_bind_intent intents[XB_BIND_MAX_INTENTS];
    uint64_t segment_sizes[XB_MACHO_DYLIB_MAX_SEGMENTS];
    uint64_t resolved_addresses[XB_BIND_MAX_INTENTS];
    size_t intent_count = 0u;
    size_t i;
    xb_bind_status parse_status;

    if (spec == NULL || spec->user_context == NULL) return 0;
    runtime_image = (xb_macho_dylib_runtime_image *)spec->user_context;
    if (image_handle != &runtime_image->mapped_image ||
        runtime_image->mapped_image.allocation == NULL ||
        runtime_image->file_bytes == NULL ||
        !xb_bind_parse_file_metadata(runtime_image->file_bytes,
                                     runtime_image->file_size, &metadata))
        return 0;
    if ((metadata.has_dyld_info == 0 &&
         runtime_image->validated_plan.rebase_stream_size != 0u) ||
        (metadata.has_dyld_info != 0 &&
         (metadata.dyld_info.rebase_size !=
              runtime_image->validated_plan.rebase_stream_size ||
          (metadata.dyld_info.rebase_size != 0u &&
           metadata.dyld_info.rebase_offset !=
              runtime_image->validated_plan.rebase_stream_offset))))
        return 0;
    if (!xb_macho_apply_classic_rebases(runtime_image)) return 0;
    if (!metadata.has_dyld_info || metadata.dyld_info.bind_size == 0u)
        return 1;
    if (context == NULL || image_index >= context->image_count ||
        context->images == NULL)
        return 0;

    current = &context->images[image_index];
    if (current->runtime_image != runtime_image ||
        current->discovery_image == NULL ||
        current->discovery_image->dependency_count >
            XB_DYLIB_METADATA_MAX_DEPENDENCIES)
        return 0;

    for (i = 0u; i < runtime_image->validated_plan.segment_count; ++i)
        segment_sizes[i] = runtime_image->validated_plan.segments[i].vm_size;

    parse_status = xb_macho_parse_classic_bind_stream(
        runtime_image->file_bytes + metadata.dyld_info.bind_offset,
        metadata.dyld_info.bind_size,
        current->discovery_image->dependency_count,
        segment_sizes, runtime_image->validated_plan.segment_count,
        intents, XB_BIND_MAX_INTENTS, &intent_count);
    if (parse_status != XB_BIND_OK) return 0;
    if (intent_count == 0u) return 1;

    memset(resolved_addresses, 0, sizeof(resolved_addresses));
    for (i = 0u; i < intent_count; ++i) {
        uint32_t ordinal = intents[i].dylib_ordinal;
        const xb_macho_runtime_discovered_dependency *dependency;
        const xb_macho_classic_binding_image *target;
        int symbol_status;

        if (ordinal == 0u ||
            (size_t)ordinal > current->discovery_image->dependency_count)
            return 0;
        dependency =
            &current->discovery_image->dependencies[(size_t)ordinal - 1u];
        if (dependency->state != XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED ||
            dependency->resolved_image_index == current->discovery_image_index ||
            !xb_bind_find_context_image(
                context, dependency->resolved_image_index, &target))
            return 0;
        if (target->runtime_image->mapped_image.allocation == NULL)
            return 0;

        symbol_status = xb_macho_find_runtime_export(
            target->runtime_image, intents[i].symbol,
            &resolved_addresses[i]);
        if (symbol_status != 1) return 0;
        if (xb_macho_select_import_bridge(
                context->bridge_registry, intents[i].symbol,
                resolved_addresses[i], &resolved_addresses[i], NULL) !=
            XB_MACHO_IMPORT_BRIDGE_OK)
            return 0;
    }

    return xb_bind_apply_to_mapped_image(
        runtime_image, intents, resolved_addresses, intent_count);
}
