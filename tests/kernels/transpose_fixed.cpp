#include "kernel.h"

// groups: 16
// Swaps the rows and columns of a 16 by 16 table. One thread of each pair does the swap.
KERNEL void kernel(int *data) {
    int row = group_number(), column = thread_number();
    if (row < column) {
        int old = data[row * 16 + column];
        data[row * 16 + column] = data[column * 16 + row];
        data[column * 16 + row] = old;
    }
}
