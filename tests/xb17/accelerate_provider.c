/* Check original Accelerate symbols and real two-level binding of LP64 DSYEV. */
#include <dlfcn.h>
#include <stdio.h>

static const char *provider =
    "/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate";

#ifndef XB17_BASELINE
typedef void eigen_fn(const char *, const char *, const int *, double *,
                      const int *, double *, double *, const int *, int *);
extern eigen_fn dsyev_;
extern eigen_fn xb17_newlapack __asm__("_dsyev$NEWLAPACK");

static int check_direct(eigen_fn *call) {
    char job = 'N', upper = 'U';
    int n = 2, lda = 2, lwork = 64, info = -999;
    double a[4], w[2], work[64];
    a[0] = 2; a[1] = 1; a[2] = 1; a[3] = 2;
    w[0] = 0; w[1] = 0;
    call(&job, &upper, &n, a, &lda, w, work, &lwork, &info);
    return info == 0 && w[0] > 0.999999999 && w[0] < 1.000000001 &&
           w[1] > 2.999999999 && w[1] < 3.000000001;
}
#endif

int main(void) {
    void *h = dlopen(provider, 2);
    if (!h) { printf("provider open failed: %s\n", dlerror()); return 1; }
    const char *preserved[] = {"vDSP_vadd", "vImageBuffer_Init", "cblas_ddot$NEWLAPACK"};
    for (int i = 0; i < 3; ++i) {
        if (!dlsym(h, preserved[i])) {
            printf("original export lost: %s\n", preserved[i]); return 2;
        }
        printf("ORIGINAL_EXPORT_OK %s\n", preserved[i]);
    }
#ifndef XB17_BASELINE
    const char *fail_loud[] = {"vImageDecodeVectorHalf", "vImageEncodeVectorHalf"};
    for (int i = 0; i < 2; ++i) {
        if (!dlsym(h, fail_loud[i])) {
            printf("fail-loud export missing: %s\n", fail_loud[i]); return 3;
        }
        /* These are upstream aborting placeholders, NOT working vImage functions. */
        printf("FAIL_LOUD_EXPORT_PRESENT_NOT_IMPLEMENTED %s\n", fail_loud[i]);
    }
    if (!check_direct(dsyev_) || !check_direct(xb17_newlapack)) return 4;
    printf("DSYEV_TWO_LEVEL_BINDING_OK\n");
#endif
    dlclose(h);
    return 0;
}
