#include "kernel.h"
// groups: 2

// The atomic is only for one workgroup, but both workgroups count in the same place.
KERNEL void kernel(int *data) {
    atomic_add_in_workgroup(&data[0], 1);  // RACE
}
