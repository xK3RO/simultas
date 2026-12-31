#include "kernel.h"

// groups: 2
// A barrier only waits for the threads of its own workgroup.
KERNEL void kernel(int *data) {
    if (global_number() == 0) {
        data[100] = 1;  // RACE
    }
    barrier();
    data[global_number()] = data[100];  // RACE
}
