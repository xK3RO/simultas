#include "kernel.h"

// groups: 4
// Counts how often each of 8 numbers is there. The first 8 places are the counters.
KERNEL void kernel(int *data) {
    int number = data[8 + global_number()] % 8;
    atomic_add(&data[number], 1);
}
