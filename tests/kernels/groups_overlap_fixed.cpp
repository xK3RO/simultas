#include "kernel.h"

// groups: 4
KERNEL void kernel(int *data) {
    data[global_number()] = group_number();
}
