#include "kernel.h"

// The last thread tells the others to go on. A race checker that runs one thread at a time
// would wait here forever.
KERNEL void kernel(int *data) {
    if (thread_number() == THREADS - 1) {
        __atomic_store_n(&data[0], 1, __ATOMIC_RELAXED);
    }
    while (__atomic_load_n(&data[0], __ATOMIC_RELAXED) != 1) {
    }
}
