#include "kernel.h"

// The first fence comes too late: the sign can be seen before the number is there.
KERNEL void kernel(int *data) {
    if (thread_number() == 0) {
        data[1] = 7;  // RACE
        __atomic_store_n(&data[0], 1, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        return;
    }
    while (!__atomic_load_n(&data[0], __ATOMIC_RELAXED)) {
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    data[thread_number() + 1] = data[1];  // RACE
}
