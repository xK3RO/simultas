#include "kernel.h"
// groups: 2

// A lock that only works inside one workgroup, used by two of them.
KERNEL void kernel(int *data) {
    int *lock = &data[0];
    while (atomic_swap_in_workgroup<__ATOMIC_ACQUIRE>(lock, -1) == -1) {  // RACE
    }
    data[1] += 1;  // RACE
    atomic_swap_in_workgroup<__ATOMIC_RELEASE>(lock, 0);  // RACE
}
