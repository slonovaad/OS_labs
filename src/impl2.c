#include <math.h>
#include <stdlib.h>
#include "contract.h"

float SinIntegral(float A, float B, float e) {
    float x = A;
    float integral = 0;
    
    while (x < B) {
        if (x + e < B) {
            integral += e * (sin(x) + sin(x + e)) / 2;
        }
        else {
            integral += (B - x) * (sin(x) + sin(B)) / 2;
        }
        x += e;
    }
    
    return integral;
}

int PrimeCount(int A, int B) {
    int* eratosfen = malloc((B + 1) * sizeof(int));

    if (eratosfen == NULL) {
        return -1;
    }

    for (int i = 0; i <= B; i++) {
        eratosfen[i] = 1;
    }
    eratosfen[1] = 0;

    for (int i = 2; i <= B; i++) {
        if (eratosfen[i]) {
            for (int j = 2 * i; j <= B; j += i) {
                eratosfen[j] = 0;
            }
        }
    }

    int count = 0;

    for (int i = A; i <= B; i++) {
        if (eratosfen[i]) {
            count++;
        }
    }

    free(eratosfen);

    return count;
}