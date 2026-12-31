#include "kernel.h"

// CUDA only allows this when all threads take the same path, and HIP copies CUDA.
KERNEL void kernel(int *data) {
    if (thread_number() == 0) {
        data[0] = 1;
        barrier();  // BARRIER
    } else {
        barrier();  // BARRIER
        data[thread_number()] = data[0];
    }
}
