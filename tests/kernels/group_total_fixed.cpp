#include "kernel.h"
// groups: 2

// Every workgroup counts for itself, and then adds that to the total with a normal atomic.
KERNEL void kernel(int *data) {
    int *mine = &data[1 + group_number()];
    atomic_add_in_workgroup(mine, 1);
    barrier();
    if (thread_number() == 0) {
        atomic_add(&data[0], *mine);
    }
}
