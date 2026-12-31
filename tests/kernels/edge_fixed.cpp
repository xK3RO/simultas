#include "kernel.h"

// groups: 4
// The results go to a second part of the memory, which nobody reads.
KERNEL void kernel(int *data) {
    int i = global_number();
    data[128 + i] = (data[i] + data[i + 1]) / 2;
}
