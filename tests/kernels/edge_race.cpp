#include "kernel.h"

// groups: 4
// Smoothing in place. The barrier helps inside a workgroup, but the last thread still
// reads the first number of the next workgroup.
KERNEL void kernel(int *data) {
    int i = global_number();
    int sum = data[i] + data[i + 1];  // RACE
    barrier();
    data[i] = sum / 2;  // RACE
}
