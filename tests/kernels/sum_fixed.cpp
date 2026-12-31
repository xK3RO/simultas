#include "../../kernel.h"

KERNEL void kernel(int *data) {
    atomic_add(&data[0], data[thread_number() + 1]);
}
