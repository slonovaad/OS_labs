#include <math.h>
#include "contract.h"

float SinIntegral(float A, float B, float e) {
    float x = A;
    float integral = 0;
    
    while (x < B) {
        if (x + e < B) {
            integral += e * sin(x);
        }
        else {
            integral += (B - x) * sin(x);
        }
        x += e;
    }

    return integral;
}

int PrimeCount(int A, int B) {
    int count = 0;

    for (int x = A; x <= B; x++) {
        int f = 1;
        for (int i = 2; i < x; i++) {
            if (x % i == 0) {
                f = 0;
                break;
            }
        }
        if (f && x > 1) {
            count++;
        }
    }

    return count;
}