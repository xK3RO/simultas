#include "kernel.h"

// groups: 4
// The number of a thread starts over in every workgroup, so they all use the same places.
KERNEL void kernel(int *data) {
    data[thread_number()] = group_number();  // RACE
}
