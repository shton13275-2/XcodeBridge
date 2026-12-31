/* Direct two-level binding via libSystem, plus independent numerical fixtures. */
extern double __tanpi(double);
extern double tan(double);
extern double sqrt(double);
extern int puts(const char *);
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
    puts("XB17_TANPI_NUMERICAL_AND_ORIGINAL_MATH_OK");
    return 0;
}
