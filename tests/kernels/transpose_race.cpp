#include "kernel.h"

// groups: 16
// Both threads of a pair try to do the same swap.
KERNEL void kernel(int *data) {
    int row = group_number(), column = thread_number();
    if (row != column) {
        int old = data[row * 16 + column];  // RACE
        data[row * 16 + column] = data[column * 16 + row];  // RACE
        data[column * 16 + row] = old;  // RACE
    }
}
