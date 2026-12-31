#include "kernel.h"

// The same with only one array, so a neighbor can change a number before it is read.
KERNEL void kernel(int *data) {
    int i = thread_number();
    for (int step = 1; step < THREADS; step *= 2) {
        if (i >= step) {
            data[i] += data[i - step];  // RACE
        }
        barrier();
    }
}
