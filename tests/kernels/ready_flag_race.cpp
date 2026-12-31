#include "kernel.h"

// Relaxed atomics set no order, so the others can see the sign before the number.
KERNEL void kernel(int *data) {
    if (thread_number() == 0) {
        data[1] = 7;  // RACE
        __atomic_store_n(&data[0], 1, __ATOMIC_RELAXED);
        return;
    }
    while (!__atomic_load_n(&data[0], __ATOMIC_RELAXED)) {
    }
    data[thread_number() + 1] = data[1];  // RACE
}
