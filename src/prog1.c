#include <stdio.h>
#include "contract.h"

int main(void) {
    int cmd;

    while (scanf("%d", &cmd) == 1) {
        switch (cmd) {
            case 1: {
                float A, B, e;
                if (scanf("%f %f %f", &A, &B, &e) != 3) {
                    break;
                }
                printf("%f\n", SinIntegral(A, B, e));
                break;
            } case 2: {
                int A, B;
                if (scanf("%d %d", &A, &B) != 2) {
                    break;
                }
                printf("%d\n", PrimeCount(A, B));
                break;
            } default: {
                printf("Unknown command\n");
                break;
            }
        }
    }
    return 0;
}