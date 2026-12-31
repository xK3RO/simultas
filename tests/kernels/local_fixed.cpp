#include "kernel.h"

// groups: 2
// Both workgroups use numbers[i], but each has its own copy.
KERNEL void kernel(int *data) {
    LOCAL int numbers[THREADS];
    int i = thread_number();
    numbers[i] = data[global_number()];
    barrier();
    data[128 + global_number()] = numbers[(i + 1) % THREADS];
}
