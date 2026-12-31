#include "kernel.h"

// Only 3 threads get to the barrier, so they wait forever.
KERNEL void kernel(int *data) {
    if (thread_number() < 3) {
        barrier();  // STUCK
    }
    data[thread_number()] = 1;
}
