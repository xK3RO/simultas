#include "kernel.h"

// There is only one workgroup here, so a fence for one is enough.
KERNEL void kernel(int *data) {
    if (global_number() == 0) {
        data[1] = 7;
        release_fence_in_workgroup();
        __atomic_store_n(&data[0], 1, __ATOMIC_RELAXED);
        return;
    }
    while (!__atomic_load_n(&data[0], __ATOMIC_RELAXED)) {
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    data[global_number() + 1] = data[1];
}
