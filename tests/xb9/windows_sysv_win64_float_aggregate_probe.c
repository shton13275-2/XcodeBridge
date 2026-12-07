extern int puts(const char *text);
typedef unsigned long long xb9_u64;
typedef struct xb9_pair { xb9_u64 lo; xb9_u64 hi; } xb9_pair;
#define XB9_SYSV_ABI __attribute__((sysv_abi))
#define XB9_WIN64_ABI __attribute__((ms_abi))
#define XB9_NOINLINE __attribute__((noinline))

typedef xb9_pair (XB9_WIN64_ABI *xb9_win64_pair_callback)(
    xb9_pair seed, xb9_u64 a, double b, xb9_u64 c, double d, xb9_u64 e,
    double f, xb9_u64 g, double h, xb9_u64 i, double j);
typedef xb9_pair (XB9_SYSV_ABI *xb9_sysv_pair_entry)(
    xb9_win64_pair_callback callback, xb9_pair seed,
    xb9_u64 a, double b, xb9_u64 c, double d, xb9_u64 e,
    double f, xb9_u64 g, double h, xb9_u64 i, double j);
typedef double (XB9_WIN64_ABI *xb9_win64_double_callback)(
    xb9_u64 a, double b, xb9_u64 c, double d, xb9_u64 e,
    double f, xb9_u64 g, double h, xb9_u64 i, double j);
typedef double (XB9_SYSV_ABI *xb9_sysv_double_entry)(
    xb9_win64_double_callback callback,
    xb9_u64 a, double b, xb9_u64 c, double d, xb9_u64 e,
    double f, xb9_u64 g, double h, xb9_u64 i, double j);

static xb9_pair XB9_WIN64_ABI XB9_NOINLINE xb9_host_pair_callback(
    xb9_pair seed, xb9_u64 a, double b, xb9_u64 c, double d, xb9_u64 e,
    double f, xb9_u64 g, double h, xb9_u64 i, double j) {
    xb9_pair result;
    result.lo = seed.lo + a + 3u * c + 5u * e + 7u * g + 9u * i;
    result.hi = seed.hi + (xb9_u64)(b * 10.0) +
                (xb9_u64)(d * 20.0) + (xb9_u64)(f * 30.0) +
                (xb9_u64)(h * 40.0) + (xb9_u64)(j * 50.0);
    return result;
}

static xb9_pair XB9_SYSV_ABI XB9_NOINLINE xb9_guest_pair_entry(
    xb9_win64_pair_callback callback, xb9_pair seed,
    xb9_u64 a, double b, xb9_u64 c, double d, xb9_u64 e,
    double f, xb9_u64 g, double h, xb9_u64 i, double j) {
    if (callback == 0) { const xb9_pair empty = {0u, 0u}; return empty; }
    return callback(seed, a, b, c, d, e, f, g, h, i, j);
}

static double XB9_WIN64_ABI XB9_NOINLINE xb9_host_double_callback(
    xb9_u64 a, double b, xb9_u64 c, double d, xb9_u64 e,
    double f, xb9_u64 g, double h, xb9_u64 i, double j) {
    return (double)a + 2.0 * b + 3.0 * (double)c + 4.0 * d +
           5.0 * (double)e + 6.0 * f + 7.0 * (double)g + 8.0 * h +
           9.0 * (double)i + 10.0 * j;
}

static double XB9_SYSV_ABI XB9_NOINLINE xb9_guest_double_entry(
    xb9_win64_double_callback callback,
    xb9_u64 a, double b, xb9_u64 c, double d, xb9_u64 e,
    double f, xb9_u64 g, double h, xb9_u64 i, double j) {
    if (callback == 0) return -1.0;
    return callback(a, b, c, d, e, f, g, h, i, j);
}

int main(void) {
    xb9_sysv_pair_entry pair_entry = xb9_guest_pair_entry;
    xb9_sysv_double_entry double_entry = xb9_guest_double_entry;
    const xb9_pair seed = {10u, 20u};
    const xb9_pair pair_result = pair_entry(
        xb9_host_pair_callback, seed,
        1u, 1.0, 2u, 2.0, 3u, 3.0, 4u, 4.0, 5u, 5.0);
    const double double_result = double_entry(
        xb9_host_double_callback,
        1u, 1.0, 2u, 2.0, 3u, 3.0, 4u, 4.0, 5u, 5.0);
    if (pair_result.lo != 105u || pair_result.hi != 570u) return 1;
    if (double_result != 205.0) return 2;
    if (puts("XB9_75_SYSV_WIN64_FLOAT_AGGREGATE_OK") < 0) return 3;
    return 0;
}
