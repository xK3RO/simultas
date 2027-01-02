#include "kernel.h"
// groups: 2

// The same, but every workgroup has its own lock and its own number.
KERNEL void kernel(int *data) {
    int *lock = &data[group_number() * 2];
    while (atomic_swap_in_workgroup<__ATOMIC_ACQUIRE>(lock, -1) == -1) {
    }
    data[group_number() * 2 + 1] += 1;
    atomic_swap_in_workgroup<__ATOMIC_RELEASE>(lock, 0);
}
