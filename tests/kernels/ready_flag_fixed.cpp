#include "kernel.h"

// Thread 0 makes a number and then says it is ready.
KERNEL void kernel(int *data) {
    if (thread_number() == 0) {
        data[1] = 7;
        __atomic_store_n(&data[0], 1, __ATOMIC_RELEASE);
        return;
    }
    while (!__atomic_load_n(&data[0], __ATOMIC_ACQUIRE)) {
    }
    data[thread_number() + 1] = data[1];
}
