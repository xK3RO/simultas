#include "kernel.h"
// groups: 2

// The sign is for both workgroups, but the first fence is only for one.
KERNEL void kernel(int *data) {
    if (global_number() == 0) {
        data[1] = 7;  // RACE
        release_fence_in_workgroup();
        __atomic_store_n(&data[0], 1, __ATOMIC_RELAXED);
        return;
    }
    while (!__atomic_load_n(&data[0], __ATOMIC_RELAXED)) {
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    data[global_number() + 1] = data[1];  // RACE
}
