#include "kernel.h"

// groups: 16
// The very last thread has no neighbor.
KERNEL void kernel(int *data) {
    LOCAL int total;
    atomic_add(&total, data[global_number() + 1]);  // OUTSIDE
}
