#if defined(__APPLE__)
_Static_assert(sizeof(long double) == 16, "Darwin x86_64 long double storage must be 16 bytes");
#elif defined(_WIN32)
_Static_assert(sizeof(long double) == 8, "Windows x64 long double must have double size");
#else
#error This probe compares only Apple Darwin and Windows x64 targets.
#endif

typedef long double (*xb9_long_double_callback)(long double value);

__attribute__((noinline)) long double xb9_long_double_identity(long double value) {
    return value;
}

__attribute__((noinline)) long double xb9_long_double_add(long double left, long double right) {
    return left + right;
}

__attribute__((noinline)) long double xb9_long_double_call(
    xb9_long_double_callback callback, long double value) {
    return callback(value);
}
