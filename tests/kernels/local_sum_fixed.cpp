#include "kernel.h"

KERNEL void kernel(int *data) {
    LOCAL int total;
    if (thread_number() == 0) {
        total = 0;
    }
    barrier();
    atomic_add(&total, data[thread_number()]);
    barrier();
    if (thread_number() == 0) {
        data[100] = total;
    }
}
