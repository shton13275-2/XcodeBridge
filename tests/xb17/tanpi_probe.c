/* Direct two-level binding via libSystem, plus independent numerical fixtures. */
extern double __tanpi(double);
extern double tan(double);
extern double sqrt(double);
extern int puts(const char *);
typedef float xb17_float4 __attribute__((vector_size(16)));
extern xb17_float4 _simd_sin_f4(xb17_float4);
extern xb17_float4 _simd_cos_f4(xb17_float4);
extern xb17_float4 _simd_pow_f4(xb17_float4, xb17_float4);
extern float sinf(float);
extern float cosf(float);
extern float powf(float, float);
#include "tanpi_reference.h"
#ifdef XB17_HOST
#include <fenv.h>
#endif

static unsigned long long magnitude_bits(double x)
{
    union { double f; unsigned long long u; } v = { x };
    return v.u & 0x7fffffffffffffffULL;
}

static int near(double x, double y)
{
    if (!__builtin_isfinite(x) || __builtin_signbit(x) != __builtin_signbit(y))
        return 0;
    unsigned long long a = magnitude_bits(x), b = magnitude_bits(y);
    return (a > b ? a-b : b-a) <= 4;
}

static int zero(double x, int sign)
{
    double y = __tanpi(x);
    return y == 0 && !!__builtin_signbit(y) == sign;
}

static int pole(double x, int sign)
{
    double y = __tanpi(x);
    return __builtin_isinf(y) && !!__builtin_signbit(y) == sign;
}

/* Allow bounded numerical differences in the native vector approximation.
 * Check sign on zero/infinity and compare finite nonzero results to scalar
 * libm. The test is numerical, not an exhaustive SIMD fenv/errno contract.
 */
static int near_float(float lhs, float rhs)
{
    if (__builtin_isnan(rhs))
        return __builtin_isnan(lhs);
    if (lhs == rhs)
        return rhs != 0 || !!__builtin_signbit(lhs) == !!__builtin_signbit(rhs);
    if (!__builtin_isfinite(lhs) || !__builtin_isfinite(rhs) ||
        !!__builtin_signbit(lhs) != !!__builtin_signbit(rhs))
        return 0;
    union { float f; unsigned u; } a = {lhs}, b = {rhs};
    return (a.u > b.u ? a.u - b.u : b.u - a.u) <= 8;
}

/* Emit raw IEEE-754 bits using the existing puts import only. */
static void print_bits(float x)
{
    union { float f; unsigned u; } v = {x};
    char s[11] = "0x00000000";
    const char digits[] = "0123456789abcdef";
    for (unsigned i=0; i<8; ++i)
        s[9-i] = digits[(v.u >> (4*i)) & 15u];
    puts(s);
}

static int check_lane(const char *name, unsigned fixture, unsigned lane,
                      float x, float y, float actual, float expected)
{
    if (near_float(actual, expected))
        return 1;
    char location[] = "fixture=0 lane=0";
    location[8] = (char)('0' + fixture);
    location[15] = (char)('0' + lane);
    puts(name);
    puts(location);
    puts("input x / input y / actual / expected (float32 hex):");
    print_bits(x);
    print_bits(y);
    print_bits(actual);
    print_bits(expected);
    return 0;
}

static int vector_math(void)
{
    int ok = 1;
    const xb17_float4 angles[] = {
        {0.0f, -0.0f, 0.5f, -1.0f},
        {3.125f, -3.125f, 15.25f, -0.25f},
        {0.25f, 0.75f, -4.5f, 7.25f}
    };
    const xb17_float4 bases[] = {
        {2, 9, -2, 0.25f}, {1, 0.5f, 7, 4}, {-1, -3, 16, 3}
    };
    const xb17_float4 exps[] = {
        {3, 0.5f, 3, -2}, {9, 2, 0, -0.5f}, {4, 3, 0.25f, 1.5f}
    };
    for (unsigned j=0; j<sizeof(angles)/sizeof(angles[0]); ++j) {
        xb17_float4 a = angles[j], x = bases[j], y = exps[j];
        xb17_float4 sr = _simd_sin_f4(a), cr = _simd_cos_f4(a);
        xb17_float4 pr = _simd_pow_f4(x, y);
        for (unsigned i=0; i<4; ++i) {
            ok &= check_lane("SIMD sin", j, i, a[i], 0, sr[i], a[i] == 0.0f ? 0.0f : sinf(a[i]));
            ok &= check_lane("SIMD cos", j, i, a[i], 0, cr[i], cosf(a[i]));
            ok &= check_lane("SIMD pow", j, i, x[i], y[i], pr[i], powf(x[i], y[i]));
        }
    }
    /* Distinct exact lane results also catch argument/register-order errors. */
    xb17_float4 p = _simd_pow_f4((xb17_float4){2,4,8,16}, (xb17_float4){1,2,3,0});
    const xb17_float4 x = {2,4,8,16}, y = {1,2,3,0}, expected = {2,16,512,1};
    for (unsigned i=0; i<4; ++i)
        ok &= check_lane("SIMD pow ABI", 3, i, x[i], y[i], p[i], expected[i]);
    return ok;
}

int main(void)
{
    if (!zero(0.,0) || !zero(-0.,1) || !zero(1.,1) || !zero(-1.,0) ||
        !zero(2.,0) || !zero(-2.,1) || !zero(0x1.0000000000001p52,1) ||
        !zero(-0x1p53,1) || !zero(0x1p1023,0))
        return 11;
    if (!pole(0.5,0) || !pole(1.5,1) || !pole(-0.5,1) || !pole(-1.5,0))
        return 12;
    if (!__builtin_isnan(__tanpi(__builtin_inf())) ||
        !__builtin_isnan(__tanpi(-__builtin_inf())) ||
        !__builtin_isnan(__tanpi(__builtin_nan(""))))
        return 13;
    if (__tanpi(0.25) != 1. || __tanpi(0.75) != -1. ||
        __tanpi(-0.25) != -1.)
        return 14;
    for (unsigned i=0; i<sizeof(fixtures)/sizeof(fixtures[0]); ++i)
        if (!near(__tanpi(fixtures[i].x), fixtures[i].y))
            return 15;
    /* Confirm the original libm exports are still reachable via libSystem. */
    volatile double a = 0.25, b = 9.;
    if (!near(tan(a), 0x1.05785a43c4c56p-2) || sqrt(b) != 3.)
        return 16;
#ifdef XB17_HOST
    feclearexcept(FE_ALL_EXCEPT);
    if (!pole(0.5,0) || !fetestexcept(FE_DIVBYZERO))
        return 17;
    feclearexcept(FE_ALL_EXCEPT);
    if (!__builtin_isnan(__tanpi(__builtin_inf())) || !fetestexcept(FE_INVALID))
        return 18;
#endif
    if (!vector_math())
        return 19;
    puts("XB17_SIMD_MATH_F4_NUMERICAL_OK");
    puts("XB17_TANPI_NUMERICAL_AND_ORIGINAL_MATH_OK");
    return 0;
}
