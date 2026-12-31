#include "kernel.h"

// groups: 2
// Each workgroup has a number of its own.
KERNEL void kernel(int *data) {
    int shared = 100 + group_number();
    if (thread_number() == 0) {
        data[shared] = 1;
    }
    barrier();
    data[global_number()] = data[shared];
}
