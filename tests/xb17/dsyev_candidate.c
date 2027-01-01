/* Independent test of the LP64 interface; only calls these three known symbols. */
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>

typedef void (*eigen_fn)(const char *, const char *, const int *, double *,
                         const int *, double *, double *, const int *, int *);
static int near(double a, double b) { return fabs(a-b) < 1e-10; }

static int solve(eigen_fn f, char uplo) {
    int n=3, lda=4, lwork=-1, info=-999;
    char job='V';
    /* Matrix with distinct eigenvalues -6, -1, 7. Deliberately poison
       the unused triangle and the padding row. */
    double orig[9]={-5,2,0,2,-2,0,0,0,7};
    double a[12], w[3]={0,0,0}, work[128], q=0;
    for (int c=0;c<3;c++) {
        for (int r=0;r<3;r++)
            a[r+c*lda]=(uplo=='U' ? r<=c : r>=c) ? orig[r+c*3] : 1234;
        a[3+c*lda]=6789;
    }
    f(&job,&uplo,&n,a,&lda,w,&q,&lwork,&info);
    if (info || !(q>=8 && q<=128)) return 1;
    lwork=(int)q;
    info=-999;
    f(&job,&uplo,&n,a,&lda,w,work,&lwork,&info);
    if (info || !near(w[0],-6) || !near(w[1],-1) || !near(w[2],7)) return 2;
    for (int c=0;c<3;c++) {
        if (a[3+c*lda]!=6789) return 3;
        for (int r=0;r<3;r++) {
            double av=0, dot=0;
            for (int k=0;k<3;k++) {
                av+=orig[r+k*3]*a[k+c*lda];
                dot+=a[k+r*lda]*a[k+c*lda];
            }
            if (!near(av,w[c]*a[r+c*lda]) || !near(dot,r==c ? 1 : 0)) return 4;
        }
    }
    job='N'; n=2; lda=2; lwork=128; info=-999;
    a[0]=2; a[1]=1; a[2]=1; a[3]=2;
    f(&job,&uplo,&n,a,&lda,w,work,&lwork,&info);
    if (info || !near(w[0],1) || !near(w[1],3)) return 5;
    job='X'; info=-999;
    f(&job,&uplo,&n,a,&lda,w,work,&lwork,&info);
    if(info!=-1) return 6;
    return 0;
}

int main(int argc, char **argv) {
    if(argc!=2) return 10;
    void *h=dlopen(argv[1],2);
    if(!h) { printf("dlopen failed: %s\n",dlerror()); return 11; }
    const char *names[]={"dsyev","dsyev_",
#ifdef XB17_ELF
        "_dsyev$NEWLAPACK" /* literal asm label of upstream when built as ELF */
#else
        "dsyev$NEWLAPACK"
#endif
    };
    for(int i=0;i<3;i++) {
        eigen_fn f=(eigen_fn)dlsym(h,names[i]);
        if(!f) { printf("unresolved: %s\n",names[i]); return 12; }
        int upper=solve(f,'U'), lower=solve(f,'L');
        if(upper || lower) {
            printf("numerical failure %s U=%d L=%d\n",names[i],upper,lower);
            return 13;
        }
        printf("DSYEV PASS %s: query, eigenvalues, eigenvectors, U/L, stride, INFO\n",names[i]);
    }
    dlclose(h);
    return 0;
}
