/* XB17 original, SDK-free x86_64 binary64 compatibility candidate.
 * Reduce before multiplying by pi. Small-angle sin/cos series are evaluated
 * in extended precision; no dependency on the replaced libm or libSystem.
 * Not a claim of correctly rounded results for every input/rounding mode.
 */
#if !defined(__x86_64__) || __LDBL_MANT_DIG__ < 64
#error "XB17 requires x86_64 extended precision"
#endif

double __tanpi(double x)
{
    if (__builtin_isnan(x))
        return x + x;
    if (__builtin_isinf(x))
        return x - x;
    if (x == 0)
        return x;
    int neg = __builtin_signbit(x);
    double a = neg ? -x : x;
    if (a >= 0x1p53)
        return neg ? -0.0 : 0.0;
    long long integer = (long long)a;
    double f = a - (double)integer;
    if (f == 0)
        return (neg ^ (int)(integer & 1)) ? -0.0 : 0.0;
    if (f == 0.5) {
        volatile double zero = 0;
        return (neg ^ (int)(integer & 1) ? -1.0 : 1.0) / zero;
    }
    if (f > 0.5) {
        f = 1.0 - f;
        neg = !neg;
    }
    if (f == 0.25)
        return neg ? -1.0 : 1.0;
    int reciprocal = f > 0.25;
    if (reciprocal)
        f = 0.5 - f;
    const long double pi = 0xc.90fdaa22168c235p-2L;
    long double t = pi * (long double)f;
    long double square = -t * t;
    long double sin_term = t, sin_sum = t;
    long double cos_term = 1, cos_sum = 1;
    for (int k = 1; k <= 14; ++k) {
        sin_term *= square / ((2*k)*(2*k+1));
        cos_term *= square / ((2*k-1)*(2*k));
        sin_sum += sin_term;
        cos_sum += cos_term;
    }
    long double result = reciprocal ? cos_sum / sin_sum : sin_sum / cos_sum;
    return (double)(neg ? -result : result);
}

/* Darwin libsystem_m vector ABI: four float lanes in XMM registers.
 * Use the stock scalar math implementation for each independent lane.
 * Non-lazy function-pointer bindings avoid introducing a libSystem cycle
 * while our provider itself is reexported by libSystem.
 */
typedef float xb17_float4 __attribute__((vector_size(16)));
extern float sinf(float);
extern float cosf(float);
extern float powf(float, float);

static float (*volatile stock_sin)(float) = sinf;
static float (*volatile stock_cos)(float) = cosf;
static float (*volatile stock_pow)(float, float) = powf;

xb17_float4 _simd_sin_f4(xb17_float4 x)
{
    xb17_float4 r;
    for (int i = 0; i < 4; ++i)
        /* Native x86_64 SIMD sin canonicalizes negative zero (CI 52992135674). */
        r[i] = x[i] == 0.0f ? 0.0f : stock_sin(x[i]);
    return r;
}

xb17_float4 _simd_cos_f4(xb17_float4 x)
{
    xb17_float4 r;
    for (int i = 0; i < 4; ++i)
        r[i] = stock_cos(x[i]);
    return r;
}

xb17_float4 _simd_pow_f4(xb17_float4 x, xb17_float4 y)
{
    xb17_float4 r;
    for (int i = 0; i < 4; ++i)
        r[i] = stock_pow(x[i], y[i]);
    return r;
}
