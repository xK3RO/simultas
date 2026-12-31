#include "kernel.h"

// The lock is opened one line too early.
KERNEL void kernel(int *data) {
    while (__atomic_exchange_n(&data[0], 1, __ATOMIC_ACQUIRE)) {
    }
    int sum = data[1] + thread_number();  // RACE
    __atomic_store_n(&data[0], 0, __ATOMIC_RELEASE);
    data[1] = sum;  // RACE
}
