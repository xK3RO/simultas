#include "kernel.h"

// data[0] is a lock: 0 is open, 1 is taken. So only one thread at a time changes data[1].
KERNEL void kernel(int *data) {
    while (__atomic_exchange_n(&data[0], 1, __ATOMIC_ACQUIRE)) {
    }
    data[1] += thread_number();
    __atomic_store_n(&data[0], 0, __ATOMIC_RELEASE);
}
