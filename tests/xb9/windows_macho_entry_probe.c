#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MH_MAGIC_64 0xFEEDFACFu
#define MH_EXECUTE 2u
#define CPU_TYPE_X86_64 0x01000007
#define CPU_SUBTYPE_X86_64_ALL 3
#define LC_SEGMENT_64 0x19u
#define LC_MAIN 0x80000028u
#define VM_PROT_READ 1
#define VM_PROT_WRITE 2
#define VM_PROT_EXECUTE 4
#define FIXTURE_FILE_SIZE 0x2000u
#define FIXTURE_ENTRY_OFFSET 0x1000u
#define MAX_FIXTURE_SIZE 0x100000u

#pragma pack(push, 1)
typedef struct mach_header_64 {
    uint32_t magic;
    int32_t cputype;
    int32_t cpusubtype;
    uint32_t filetype;
    uint32_t ncmds;
    uint32_t sizeofcmds;
    uint32_t flags;
    uint32_t reserved;
} mach_header_64;

typedef struct load_command {
    uint32_t cmd;
    uint32_t cmdsize;
} load_command;

typedef struct segment_command_64 {
    uint32_t cmd;
    uint32_t cmdsize;
    char segname[16];
    uint64_t vmaddr;
    uint64_t vmsize;
    uint64_t fileoff;
    uint64_t filesize;
    int32_t maxprot;
    int32_t initprot;
    uint32_t nsects;
    uint32_t flags;
} segment_command_64;

typedef struct entry_point_command {
    uint32_t cmd;
    uint32_t cmdsize;
    uint64_t entryoff;
    uint64_t stacksize;
} entry_point_command;
#pragma pack(pop)

_Static_assert(sizeof(mach_header_64) == 32, "mach_header_64 layout mismatch");
_Static_assert(sizeof(segment_command_64) == 72, "segment_command_64 layout mismatch");
_Static_assert(sizeof(entry_point_command) == 24, "entry_point_command layout mismatch");

typedef enum probe_status {
    PROBE_EXECUTED = 0,
    PROBE_IO_ERROR = 1,
    PROBE_INVALID_MACHO = 2,
    PROBE_UNSUPPORTED_ARCH = 3,
    PROBE_INVALID_ENTRY = 4,
    PROBE_MAP_FAILED = 5,
    PROBE_PROTECT_FAILED = 6
} probe_status;

typedef struct probe_result {
    probe_status status;
    int allocation_attempted;
    int entry_return;
} probe_result;

typedef int(__cdecl *guest_entry_fn)(void);

static const unsigned char expected_entry_code[6] = {
    0xB8, 0x2A, 0x00, 0x00, 0x00, 0xC3
};

static const wchar_t *status_name(probe_status status) {
    switch (status) {
    case PROBE_EXECUTED:
        return L"executed";
    case PROBE_IO_ERROR:
        return L"io_error";
    case PROBE_INVALID_MACHO:
        return L"invalid_macho";
    case PROBE_UNSUPPORTED_ARCH:
        return L"unsupported_architecture";
    case PROBE_INVALID_ENTRY:
        return L"invalid_entry";
    case PROBE_MAP_FAILED:
        return L"map_failed";
    case PROBE_PROTECT_FAILED:
        return L"protect_failed";
    default:
        return L"unknown";
    }
}

static int read_fixture(const wchar_t *path, unsigned char **bytes, size_t *size) {
    HANDLE file = INVALID_HANDLE_VALUE;
    LARGE_INTEGER length;
    DWORD bytes_read = 0;
    unsigned char *buffer = NULL;
    int ok = 0;

    *bytes = NULL;
    *size = 0;

    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return 0;
    }
    if (!GetFileSizeEx(file, &length) || length.QuadPart <= 0 ||
        length.QuadPart > (LONGLONG)MAX_FIXTURE_SIZE) {
        goto cleanup;
    }

    buffer = (unsigned char *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)length.QuadPart);
    if (buffer == NULL) {
        goto cleanup;
    }
    if (!ReadFile(file, buffer, (DWORD)length.QuadPart, &bytes_read, NULL) ||
        bytes_read != (DWORD)length.QuadPart) {
        goto cleanup;
    }

    *bytes = buffer;
    *size = (size_t)length.QuadPart;
    buffer = NULL;
    ok = 1;

cleanup:
    if (buffer != NULL) {
        HeapFree(GetProcessHeap(), 0, buffer);
    }
    CloseHandle(file);
    return ok;
}

static probe_result inspect_and_run(const wchar_t *path) {
    probe_result result = { PROBE_IO_ERROR, 0, 0 };
    unsigned char *file_bytes = NULL;
    size_t file_size = 0;
    mach_header_64 header;
    segment_command_64 segment;
    entry_point_command entry;
    int have_segment = 0;
    int have_entry = 0;
    size_t command_offset;
    size_t command_end;
    uint64_t entry_file_offset;
    void *mapped = NULL;
    DWORD old_protection = 0;
    union {
        void *object_pointer;
        guest_entry_fn function_pointer;
    } callable;

    memset(&header, 0, sizeof(header));
    memset(&segment, 0, sizeof(segment));
    memset(&entry, 0, sizeof(entry));
    callable.object_pointer = NULL;

    if (!read_fixture(path, &file_bytes, &file_size)) {
        return result;
    }

    result.status = PROBE_INVALID_MACHO;
    if (file_size != FIXTURE_FILE_SIZE || file_size < sizeof(header)) {
        goto cleanup;
    }
    memcpy(&header, file_bytes, sizeof(header));

    if (header.magic != MH_MAGIC_64 || header.filetype != MH_EXECUTE ||
        header.flags != 0 || header.ncmds != 2 || header.sizeofcmds !=
            sizeof(segment_command_64) + sizeof(entry_point_command) ||
        header.reserved != 0) {
        goto cleanup;
    }
    if (header.cputype != CPU_TYPE_X86_64 ||
        header.cpusubtype != CPU_SUBTYPE_X86_64_ALL) {
        result.status = PROBE_UNSUPPORTED_ARCH;
        goto cleanup;
    }

    command_offset = sizeof(header);
    command_end = command_offset + header.sizeofcmds;
    if (command_end > file_size) {
        goto cleanup;
    }

    for (uint32_t index = 0; index < header.ncmds; ++index) {
        load_command command;
        if (command_offset > command_end ||
            command_end - command_offset < sizeof(command)) {
            goto cleanup;
        }
        memcpy(&command, file_bytes + command_offset, sizeof(command));
        if (command.cmdsize < sizeof(command) ||
            command.cmdsize > command_end - command_offset) {
            goto cleanup;
        }

        if (command.cmd == LC_SEGMENT_64) {
            if (have_segment || command.cmdsize != sizeof(segment)) {
                goto cleanup;
            }
            memcpy(&segment, file_bytes + command_offset, sizeof(segment));
            have_segment = 1;
        } else if (command.cmd == LC_MAIN) {
            if (have_entry || command.cmdsize != sizeof(entry)) {
                goto cleanup;
            }
            memcpy(&entry, file_bytes + command_offset, sizeof(entry));
            have_entry = 1;
        } else {
            goto cleanup;
        }
        command_offset += command.cmdsize;
    }

    if (command_offset != command_end || !have_segment || !have_entry) {
        goto cleanup;
    }

    if (memcmp(segment.segname, "__TEXT", 6) != 0 ||
        segment.nsects != 0 ||
        segment.fileoff != 0 ||
        segment.filesize != file_size ||
        segment.vmsize != file_size ||
        segment.maxprot != (VM_PROT_READ | VM_PROT_EXECUTE) ||
        segment.initprot != (VM_PROT_READ | VM_PROT_EXECUTE) ||
        (segment.vmaddr & 0xFFFu) != 0 ||
        (segment.vmsize & 0xFFFu) != 0 ||
        segment.vmaddr > UINT64_MAX - segment.vmsize ||
        segment.fileoff > UINT64_MAX - segment.filesize ||
        segment.fileoff + segment.filesize > file_size) {
        goto cleanup;
    }

    result.status = PROBE_INVALID_ENTRY;
    if (entry.stacksize != 0 || entry.entryoff < segment.fileoff) {
        goto cleanup;
    }
    entry_file_offset = entry.entryoff - segment.fileoff;
    if (entry_file_offset != FIXTURE_ENTRY_OFFSET ||
        entry_file_offset > segment.filesize ||
        sizeof(expected_entry_code) > segment.filesize - entry_file_offset ||
        memcmp(file_bytes + (size_t)entry_file_offset, expected_entry_code,
               sizeof(expected_entry_code)) != 0) {
        goto cleanup;
    }

    result.allocation_attempted = 1;
    mapped = VirtualAlloc(NULL, (SIZE_T)segment.vmsize,
                          MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (mapped == NULL) {
        result.status = PROBE_MAP_FAILED;
        goto cleanup;
    }

    memcpy(mapped, file_bytes, file_size);
    if (!VirtualProtect(mapped, (SIZE_T)segment.vmsize,
                        PAGE_EXECUTE_READ, &old_protection)) {
        result.status = PROBE_PROTECT_FAILED;
        goto cleanup;
    }
    if (!FlushInstructionCache(GetCurrentProcess(), mapped,
                               (SIZE_T)segment.vmsize)) {
        result.status = PROBE_PROTECT_FAILED;
        goto cleanup;
    }

    callable.object_pointer = (unsigned char *)mapped + (size_t)entry_file_offset;
    result.entry_return = callable.function_pointer();
    result.status = PROBE_EXECUTED;

cleanup:
    if (mapped != NULL) {
        VirtualFree(mapped, 0, MEM_RELEASE);
    }
    if (file_bytes != NULL) {
        HeapFree(GetProcessHeap(), 0, file_bytes);
    }
    return result;
}

int wmain(int argc, wchar_t **argv) {
    probe_result valid;
    probe_result wrong_arch;
    probe_result bad_entry;

    if (argc != 4) {
        fwprintf(stderr,
                 L"usage: windows_macho_entry_probe.exe <valid> <wrong-arch> <bad-entry>\n");
        return 2;
    }

    valid = inspect_and_run(argv[1]);
    wrong_arch = inspect_and_run(argv[2]);
    bad_entry = inspect_and_run(argv[3]);

    wprintf(
        L"{\"valid\":{\"status\":\"%ls\",\"return\":%d,\"allocation_attempted\":%ls},"
        L"\"wrong_arch\":{\"status\":\"%ls\",\"allocation_attempted\":%ls},"
        L"\"bad_entry\":{\"status\":\"%ls\",\"allocation_attempted\":%ls}}\n",
        status_name(valid.status), valid.entry_return,
        valid.allocation_attempted ? L"true" : L"false",
        status_name(wrong_arch.status),
        wrong_arch.allocation_attempted ? L"true" : L"false",
        status_name(bad_entry.status),
        bad_entry.allocation_attempted ? L"true" : L"false");

    if (valid.status != PROBE_EXECUTED || valid.entry_return != 42 ||
        !valid.allocation_attempted ||
        wrong_arch.status != PROBE_UNSUPPORTED_ARCH ||
        wrong_arch.allocation_attempted ||
        bad_entry.status != PROBE_INVALID_ENTRY ||
        bad_entry.allocation_attempted) {
        fwprintf(stderr, L"FAIL: controlled Mach-O loader expectations were not met\n");
        return 1;
    }

    wprintf(L"XB9_14_WINDOWS_MACHO_ENTRY_OK\n");
    return 0;
}
