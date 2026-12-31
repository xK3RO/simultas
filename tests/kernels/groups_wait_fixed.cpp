#include "kernel.h"

// groups: 3
// The last workgroup adds up its numbers and tells the others when the sum is ready.
KERNEL void kernel(int *data) {
    LOCAL int numbers[THREADS];
    numbers[thread_number()] = group_number();
    barrier();
    if (thread_number() != 0) {
        return;
    }
    if (group_number() == 2) {
        for (int i = 0; i < THREADS; i++) {
            data[1] += numbers[i];
        }
        __atomic_store_n(&data[0], 1, __ATOMIC_RELEASE);
        return;
    }
    while (!__atomic_load_n(&data[0], __ATOMIC_ACQUIRE)) {
    }
    data[10 + group_number()] = data[1];
}
