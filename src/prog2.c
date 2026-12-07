#include <stdio.h>
#include <dlfcn.h>
#include "contract.h"

typedef float (*SinIntegralFunc)(float, float, float);
typedef int (*PrimeCountFunc)(int, int);

static void *handle = NULL;
static SinIntegralFunc pSinIntegral = NULL;
static PrimeCountFunc pPrimeCount = NULL;
static int current = 0;

int load_impl(int impl) {
    const char *path = (impl == 1) ? "./libimpl1.so" : "./libimpl2.so";

    if (handle != NULL) {
        dlclose(handle);
        handle = NULL;
        pSinIntegral = NULL;
        pPrimeCount  = NULL;
    }

    handle = dlopen(path, RTLD_NOW);
    if (handle == NULL) {
        fprintf(stderr, "dlopen(%s): %s\n", path, dlerror());
        return 0;
    }

    dlerror();
    pSinIntegral = (SinIntegralFunc)dlsym(handle, "SinIntegral");
    char *err = dlerror();
    if (err != NULL) {
        fprintf(stderr, "dlsym(SinIntegral): %s\n", err);
        dlclose(handle);
        handle = NULL;
        return 0;
    }

    dlerror();
    pPrimeCount = (PrimeCountFunc)dlsym(handle, "PrimeCount");
    err = dlerror();
    if (err != NULL) {
        fprintf(stderr, "dlsym(PrimeCount): %s\n", err);
        dlclose(handle);
        handle = NULL;
        pSinIntegral = NULL;
        return 0;
    }

    current = impl;
    printf("Implementation %d loaded (%s)\n", impl, path);
    return 1;
}

int main(void) {
    if (!load_impl(1)) {
        return 1;
    }

    int cmd;
    while (scanf("%d", &cmd) == 1) {
        switch (cmd) {
        case 1: {
            float A, B, e;
            if (scanf("%f %f %f", &A, &B, &e) != 3) {
                if (handle != NULL) {
                    dlclose(handle);
                }
                return 0;
            }
            printf("%f\n", pSinIntegral(A, B, e));
            break;
        }
        case 2: {
            int A, B;
            if (scanf("%d %d", &A, &B) != 2) return 0;
            printf("%d\n", pPrimeCount(A, B));
            break;
        }
        case 0: {
            int next;
            if (current == 1) {
                next = 2;
            } else {
                next = 1;
            }
            if (!load_impl(next)) {
                if (!load_impl(current)) {
                    fprintf(stderr, "No implementation available\n");
                    return 1;
                }
            }
            break;
        }
        default:
            printf("Unknown command\n");
            break;
        }
    }

    if (handle != NULL) {
        dlclose(handle);
    }
    return 0;
}