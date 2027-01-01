#include "kernel.h"

// Like ready_flag_fixed, but with fences that set the order for the relaxed atomics.
KERNEL void kernel(int *data) {
    if (thread_number() == 0) {
        data[1] = 7;
        __atomic_thread_fence(__ATOMIC_RELEASE);
        __atomic_store_n(&data[0], 1, __ATOMIC_RELAXED);
        return;
    }
    while (!__atomic_load_n(&data[0], __ATOMIC_RELAXED)) {
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    data[thread_number() + 1] = data[1];
}
