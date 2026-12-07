typedef unsigned long long xb9_u64;

#define XB9_SYSV_ABI __attribute__((sysv_abi))
#define XB9_WIN64_ABI __attribute__((ms_abi))

extern int puts(const char *text);

typedef xb9_u64 (XB9_WIN64_ABI *xb9_win64_host_callback)(
    xb9_u64 a, xb9_u64 b, xb9_u64 c, xb9_u64 d,
    xb9_u64 e, xb9_u64 f, xb9_u64 g, xb9_u64 h);

typedef xb9_u64 (XB9_SYSV_ABI *xb9_sysv_guest_entry)(
    xb9_win64_host_callback callback,
    xb9_u64 a, xb9_u64 b, xb9_u64 c, xb9_u64 d,
    xb9_u64 e, xb9_u64 f, xb9_u64 g, xb9_u64 h);

/* This represents a native Windows function called by SysV guest code. */
static xb9_u64 XB9_WIN64_ABI xb9_host_callback(
    xb9_u64 a, xb9_u64 b, xb9_u64 c, xb9_u64 d,
    xb9_u64 e, xb9_u64 f, xb9_u64 g, xb9_u64 h) {
    volatile xb9_u64 scratch[4];
    scratch[0] = a;
    scratch[1] = d;
    scratch[2] = f;
    scratch[3] = h;
    return scratch[0] + 3u * b + 5u * c + 7u * scratch[1] +
           11u * e + 13u * scratch[2] + 17u * g + 19u * scratch[3];
}

/* This represents a Darwin/SysV guest entry calling back into Windows. */
static xb9_u64 XB9_SYSV_ABI xb9_guest_entry(
    xb9_win64_host_callback callback,
    xb9_u64 a, xb9_u64 b, xb9_u64 c, xb9_u64 d,
    xb9_u64 e, xb9_u64 f, xb9_u64 g, xb9_u64 h) {
    if (callback == 0) return 0u;
    return callback(a, b, c, d, e, f, g, h);
}

int main(void) {
    /* Windows-host code enters a function explicitly marked SysV ABI. */
    xb9_sysv_guest_entry guest = xb9_guest_entry;
    const xb9_u64 observed = guest(
        xb9_host_callback, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u);
    if (observed != 454u) return 1;
    return puts("XB9_74_SYSV_WIN64_CALL_GATE_OK") == 0 ? 0 : 1;
}
