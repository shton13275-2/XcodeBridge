// Small source used only to produce a genuine Mach-O object with Apple Clang.
// The object is inspected as metadata; it is never executed.
__attribute__((noinline))
int xcodebridge_cross_check(int value) {
    return value + 7;
}
