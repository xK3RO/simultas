#include "kernel.h"

// groups: 2
// Threads of one workgroup pass numbers on through local memory, without waiting.
KERNEL void kernel(int *data) {
    LOCAL int numbers[THREADS];
    int i = thread_number();
    numbers[i] = data[global_number()];  // RACE
    data[128 + global_number()] = numbers[(i + 1) % THREADS];  // RACE
}
