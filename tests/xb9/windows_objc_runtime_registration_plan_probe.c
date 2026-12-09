#include "objc_runtime_registration_plan.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_VM_BASE UINT64_C(0x100000000)
#define TEST_IMAGE_SIZE 4096u
#define TEST_DEPENDENCY_NAME "/usr/lib/libXB9Base.dylib"

static void copy_string(char *destination, size_t capacity,
                        const char *source) {
    size_t length = strlen(source);
    if (length >= capacity) length = capacity - 1u;
    memcpy(destination, source, length);
    destination[length] = '\0';
}

static void set_metadata_class(
    xb9_objc_metadata_class *record,
    const char *name,
    uint64_t address,
    uint64_t superclass_address,
    size_t first_method,
    size_t method_count) {
    memset(record, 0, sizeof(*record));
    copy_string(record->name, sizeof(record->name), name);
    record->class_vm_address = address;
    record->superclass_vm_address = superclass_address;
    record->first_method = first_method;
    record->method_count = method_count;
}

static void set_bound_parent(
    xb9_objc_metadata_class *record,
    int32_t ordinal,
    const char *symbol) {
    record->superclass_vm_address = 0u;
    record->superclass_is_bound = 1u;
    record->superclass_library_ordinal = ordinal;
    copy_string(record->superclass_import_symbol,
                sizeof(record->superclass_import_symbol), symbol);
}

static void set_method(
    xb9_objc_metadata_method *method,
    uint64_t entry,
    uint64_t selector_address,
    uint64_t implementation,
    uint8_t relative,
    const char *selector,
    const char *encoding) {
    memset(method, 0, sizeof(*method));
    method->entry_vm_address = entry;
    method->selector_vm_address = selector_address;
    method->implementation_vm_address = implementation;
    method->relative_entry = relative;
    copy_string(method->selector, sizeof(method->selector), selector);
    copy_string(method->type_encoding, sizeof(method->type_encoding), encoding);
}

static void set_root_segments(xb_macho_loaded_image *image) {
    image->minimum_vm_address = TEST_VM_BASE;
    image->allocation_size = TEST_IMAGE_SIZE;
    image->segment_count = 2u;
    image->segments[0].vm_address = TEST_VM_BASE + 0x500u;
    image->segments[0].vm_size = 0x600u;
    image->segments[0].initial_protection = 1;
    image->segments[1].vm_address = TEST_VM_BASE + 0xB00u;
    image->segments[1].vm_size = 0x100u;
    image->segments[1].initial_protection = 5;
}

static void set_dylib_segments(xb_macho_mapped_dylib *image) {
    image->minimum_vm_address = TEST_VM_BASE;
    image->allocation_size = TEST_IMAGE_SIZE;
    image->segment_count = 2u;
    image->segments[0].vm_address = TEST_VM_BASE + 0x500u;
    image->segments[0].vm_size = 0x600u;
    image->segments[0].initial_protection = 1;
    image->segments[1].vm_address = TEST_VM_BASE + 0xB00u;
    image->segments[1].vm_size = 0x100u;
    image->segments[1].initial_protection = 5;
    copy_string(image->install_name, sizeof(image->install_name),
                TEST_DEPENDENCY_NAME);
}

static void install_superclass_pointer(
    uint8_t *image,
    size_t class_offset,
    uintptr_t superclass_host) {
    memcpy(image + class_offset + XB9_OBJC_RUNTIME_SUPERCLASS_FIELD_OFFSET,
           &superclass_host, sizeof(superclass_host));
}

typedef struct test_context {
    xb_macho_runtime_discovery_result discovery;
    xb_macho_runtime_application_result application;
    xb9_objc_metadata_image_view metadata_images[2];
    const char *root_dependencies[1];
    xb9_objc_metadata_class root_classes[2];
    xb9_objc_metadata_class base_classes[1];
    xb9_objc_metadata_method root_methods[2];
    xb9_objc_metadata_method base_methods[1];
    uint8_t *root_bytes;
    uint8_t *base_bytes;
    uint8_t *root_mapping;
    uint8_t *base_mapping;
} test_context;

static int initialize_context(test_context *context) {
    xb_macho_runtime_dependency_mapping_image *mapped_dependency;
    xb_macho_runtime_image_result *transaction_image;
    uintptr_t base_class_host;

    memset(context, 0, sizeof(*context));
    context->root_bytes = (uint8_t *)calloc(TEST_IMAGE_SIZE, 1u);
    context->base_bytes = (uint8_t *)calloc(TEST_IMAGE_SIZE, 1u);
    context->root_mapping = (uint8_t *)calloc(TEST_IMAGE_SIZE, 1u);
    context->base_mapping = (uint8_t *)calloc(TEST_IMAGE_SIZE, 1u);
    if (context->root_bytes == NULL || context->base_bytes == NULL ||
        context->root_mapping == NULL || context->base_mapping == NULL)
        return 0;

    context->discovery.image_count = 2u;
    context->discovery.images[0].is_root = 1u;
    context->discovery.images[0].selected_slice_size = TEST_IMAGE_SIZE;
    copy_string(context->discovery.images[0].macho_path,
                sizeof(context->discovery.images[0].macho_path),
                "/Xcode.app/Contents/MacOS/Xcode");
    context->discovery.images[0].dependency_count = 1u;
    copy_string(context->discovery.images[0].dependencies[0].install_name,
                sizeof(context->discovery.images[0].dependencies[0].install_name),
                TEST_DEPENDENCY_NAME);
    context->discovery.images[0].dependencies[0].load_command =
        UINT32_C(0x0000000C);
    context->discovery.images[0].dependencies[0].resolved_image_index = 1u;
    context->discovery.images[0].dependencies[0].state =
        XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED;

    context->discovery.images[1].is_root = 0u;
    context->discovery.images[1].selected_slice_size = TEST_IMAGE_SIZE;
    copy_string(context->discovery.images[1].install_name,
                sizeof(context->discovery.images[1].install_name),
                TEST_DEPENDENCY_NAME);

    set_metadata_class(&context->root_classes[0], "XB9App",
                       TEST_VM_BASE + 0x500u, 0u, 0u, 1u);
    set_metadata_class(&context->root_classes[1], "XB9Child",
                       TEST_VM_BASE + 0x540u, 0u, 1u, 1u);
    set_bound_parent(&context->root_classes[1], 1,
                     "_OBJC_CLASS_$_XB9Base");
    set_metadata_class(&context->base_classes[0], "XB9Base",
                       TEST_VM_BASE + 0x500u, 0u, 0u, 1u);

    set_method(&context->root_methods[0],
               TEST_VM_BASE + 0x708u, TEST_VM_BASE + 0x930u, TEST_VM_BASE + 0xB00u,
               0u, "appMethod", "v@:");
    set_method(&context->root_methods[1],
               TEST_VM_BASE + 0x748u, TEST_VM_BASE + 0x940u, TEST_VM_BASE + 0xB10u,
               1u, "childMethod", "q@:q");
    set_method(&context->base_methods[0],
               TEST_VM_BASE + 0x708u, TEST_VM_BASE + 0x930u,
               TEST_VM_BASE + 0xB00u, 0u, "baseMethod", "v@:");

    context->root_dependencies[0] = TEST_DEPENDENCY_NAME;
    context->metadata_images[0].install_name =
        context->discovery.images[0].macho_path;
    context->metadata_images[0].dependency_install_names =
        context->root_dependencies;
    context->metadata_images[0].dependency_count = 1u;
    context->metadata_images[0].classes = context->root_classes;
    context->metadata_images[0].class_count = 2u;
    context->metadata_images[0].methods = context->root_methods;
    context->metadata_images[0].method_count = 2u;

    context->metadata_images[1].install_name = TEST_DEPENDENCY_NAME;
    context->metadata_images[1].classes = context->base_classes;
    context->metadata_images[1].class_count = 1u;
    context->metadata_images[1].methods = context->base_methods;
    context->metadata_images[1].method_count = 1u;

    context->application.root_file_bytes = context->root_bytes;
    context->application.root_file_size = TEST_IMAGE_SIZE;
    context->application.root_image.allocation = context->root_mapping;
    context->application.root_image.dependency_count = 1u;
    context->application.root_image.chained_bind_count = 1u;
    context->application.root_image.chained_binds_applied = 1;
    set_root_segments(&context->application.root_image);

    context->application.dylibs.image_count = 1u;
    context->application.dylibs.transaction.status = XB_MACHO_RUNTIME_OK;
    context->application.dylibs.transaction.image_count = 1u;
    context->application.dylibs.transaction.bound_count = 1u;
    mapped_dependency = &context->application.dylibs.images[0];
    mapped_dependency->discovery_image_index = 1u;
    mapped_dependency->runtime_image.file_bytes = context->base_bytes;
    mapped_dependency->runtime_image.file_size = TEST_IMAGE_SIZE;
    mapped_dependency->runtime_image.validated_plan.dependency_count = 0u;
    copy_string(
        mapped_dependency->runtime_image.validated_plan.install_name,
        sizeof(mapped_dependency->runtime_image.validated_plan.install_name),
        TEST_DEPENDENCY_NAME);
    mapped_dependency->runtime_image.mapped_image.allocation =
        context->base_mapping;
    set_dylib_segments(&mapped_dependency->runtime_image.mapped_image);

    transaction_image = &context->application.dylibs.transaction.images[0];
    transaction_image->mapped = 1u;
    transaction_image->bound = 1u;
    transaction_image->last_lifecycle_state = XB_IMAGE_BOUND;
    transaction_image->image_handle =
        &mapped_dependency->runtime_image.mapped_image;

    base_class_host = (uintptr_t)(context->base_mapping + 0x500u);
    copy_string((char *)context->root_mapping + 0x930u, 32u, "appMethod");
    copy_string((char *)context->root_mapping + 0x940u, 32u, "childMethod");
    copy_string((char *)context->base_mapping + 0x930u, 32u, "baseMethod");
    install_superclass_pointer(context->root_mapping, 0x500u, 0u);
    install_superclass_pointer(context->root_mapping, 0x540u, base_class_host);
    install_superclass_pointer(context->base_mapping, 0x500u, 0u);

    return 1;
}

static void release_context(test_context *context) {
    free(context->root_bytes);
    free(context->base_bytes);
    free(context->root_mapping);
    free(context->base_mapping);
    memset(context, 0, sizeof(*context));
}

static int build_plan(
    test_context *context,
    xb9_objc_runtime_class_candidate *classes,
    size_t class_capacity,
    size_t *class_count,
    xb9_objc_runtime_method_candidate *methods,
    size_t method_capacity,
    size_t *method_count,
    xb9_objc_registration_diagnostic *diagnostic) {
    return (int)xb9_objc_runtime_registration_plan_build(
        &context->discovery, &context->application,
        context->metadata_images, 2u,
        classes, class_capacity, class_count,
        methods, method_capacity, method_count, diagnostic);
}

static int test_successful_mapped_candidate_plan(void) {
    test_context context;
    xb9_objc_runtime_class_candidate classes[3];
    xb9_objc_runtime_method_candidate methods[3];
    xb9_objc_registration_diagnostic diagnostic;
    size_t class_count = 0u, method_count = 0u;
    int status;

    if (!initialize_context(&context)) return 1;
    status = build_plan(&context, classes, 3u, &class_count,
                       methods, 3u, &method_count, &diagnostic);
    if (status != XB9_OBJC_REGISTRATION_OK ||
        class_count != 3u || method_count != 3u)
        return 2;
    if (strcmp(classes[0].name, "XB9App") != 0 ||
        strcmp(classes[1].name, "XB9Child") != 0 ||
        strcmp(classes[2].name, "XB9Base") != 0)
        return 3;
    if (classes[1].superclass_resolution !=
            XB9_OBJC_SUPERCLASS_RESOLVED_IMPORTED ||
        classes[1].superclass_class_index != 2u ||
        classes[1].superclass_host_address !=
            (uintptr_t)(context.base_mapping + 0x500u))
        return 4;
    if (methods[0].implementation_host_address !=
            (uintptr_t)(context.root_mapping + 0xB00u) ||
        methods[1].relative_entry == 0u ||
        methods[2].implementation_host_address !=
            (uintptr_t)(context.base_mapping + 0xB00u))
        return 5;
    if (classes[0].first_method != 0u || classes[1].first_method != 1u ||
        classes[2].first_method != 2u ||
        strcmp(methods[1].selector, "childMethod") != 0 ||
        strcmp(methods[1].type_encoding, "q@:q") != 0)
        return 6;

    release_context(&context);
    return 0;
}

static int test_superclass_pointer_mismatch_is_atomic(void) {
    test_context context;
    xb9_objc_runtime_class_candidate classes[3];
    xb9_objc_runtime_method_candidate methods[3];
    xb9_objc_registration_diagnostic diagnostic;
    size_t class_count = 55u, method_count = 77u;
    uintptr_t wrong_parent;
    int status;

    if (!initialize_context(&context)) return 1;
    wrong_parent = (uintptr_t)(context.root_mapping + 0x500u);
    install_superclass_pointer(context.root_mapping, 0x540u, wrong_parent);
    memset(classes, 0, sizeof(classes));
    memset(methods, 0, sizeof(methods));
    classes[0].name[0] = 'Q';
    methods[0].selector[0] = 'M';
    status = build_plan(&context, classes, 3u, &class_count,
                        methods, 3u, &method_count, &diagnostic);
    if (status != XB9_OBJC_REGISTRATION_SUPERCLASS_POINTER_MISMATCH ||
        class_count != 0u || method_count != 0u ||
        classes[0].name[0] != 'Q' || methods[0].selector[0] != 'M')
        return 2;
    release_context(&context);
    return 0;
}

static int test_capacity_and_mapping_readiness(void) {
    test_context context;
    xb9_objc_runtime_class_candidate classes[3];
    xb9_objc_runtime_method_candidate methods[3];
    xb9_objc_registration_diagnostic diagnostic;
    size_t class_count = 9u, method_count = 9u;
    int status;

    if (!initialize_context(&context)) return 1;
    classes[0].name[0] = 'C';
    methods[0].selector[0] = 'S';
    status = build_plan(&context, classes, 2u, &class_count,
                        methods, 3u, &method_count, &diagnostic);
    if (status != XB9_OBJC_REGISTRATION_CAPACITY_EXCEEDED ||
        class_count != 0u || method_count != 0u ||
        classes[0].name[0] != 'C' || methods[0].selector[0] != 'S')
        return 2;

    context.application.dylibs.transaction.bound_count = 0u;
    class_count = 9u;
    method_count = 9u;
    status = build_plan(&context, classes, 3u, &class_count,
                        methods, 3u, &method_count, &diagnostic);
    if (status != XB9_OBJC_REGISTRATION_APPLICATION_NOT_READY ||
        class_count != 0u || method_count != 0u)
        return 3;

    release_context(&context);
    return 0;
}

static int test_unresolved_superclass_and_non_executable_imp(void) {
    test_context context;
    xb9_objc_runtime_class_candidate classes[3];
    xb9_objc_runtime_method_candidate methods[3];
    xb9_objc_registration_diagnostic diagnostic;
    size_t class_count = 9u, method_count = 9u;
    int status;

    if (!initialize_context(&context)) return 1;
    copy_string(context.root_classes[1].superclass_import_symbol,
                sizeof(context.root_classes[1].superclass_import_symbol),
                "_OBJC_CLASS_$_NotPresent");
    status = build_plan(&context, classes, 3u, &class_count,
                        methods, 3u, &method_count, &diagnostic);
    if (status != XB9_OBJC_REGISTRATION_SUPERCLASS_UNRESOLVED ||
        class_count != 0u || method_count != 0u)
        return 2;

    copy_string(context.root_classes[1].superclass_import_symbol,
                sizeof(context.root_classes[1].superclass_import_symbol),
                "_OBJC_CLASS_$_XB9Base");
    context.application.root_image.segments[1].initial_protection = 1;
    class_count = 9u;
    method_count = 9u;
    status = build_plan(&context, classes, 3u, &class_count,
                        methods, 3u, &method_count, &diagnostic);
    if (status != XB9_OBJC_REGISTRATION_IMPLEMENTATION_NOT_EXECUTABLE ||
        class_count != 0u || method_count != 0u)
        return 3;

    release_context(&context);
    return 0;
}

int main(void) {
    int result = test_successful_mapped_candidate_plan();
    if (result != 0) return 10 + result;
    result = test_superclass_pointer_mismatch_is_atomic();
    if (result != 0) return 20 + result;
    result = test_capacity_and_mapping_readiness();
    if (result != 0) return 30 + result;
    result = test_unresolved_superclass_and_non_executable_imp();
    if (result != 0) return 40 + result;
    puts("XB9_121_MAPPED_IMAGE_CLASS_REGISTRATION_CANDIDATES_OK");
    puts("XB9_121_CROSS_IMAGE_SUPERCLASS_POINTER_VERIFICATION_OK");
    puts("XB9_121_METHOD_ENTRY_AND_EXECUTABLE_IMP_VALIDATION_OK");
    puts("XB9_121_UNRESOLVED_CAPACITY_AND_ATOMIC_FAILURE_OK");
    return 0;
}
