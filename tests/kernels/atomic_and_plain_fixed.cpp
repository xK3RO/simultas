#include "../../kernel.h"

KERNEL void kernel(int *data) {
    int i = thread_number();
    atomic_add(&data[0], 1);
    barrier();
    data[32 + i] = data[0];
}
