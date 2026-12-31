#include "kernel.h"

// The barrier comes too late, after the first thread already read the total.
KERNEL void kernel(int *data) {
    LOCAL int total;
    if (thread_number() == 0) {
        total = 0;
    }
    barrier();
    atomic_add(&total, data[thread_number()]);  // RACE
    if (thread_number() == 0) {
        data[100] = total;  // RACE
    }
    barrier();
}
