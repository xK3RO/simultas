#include "kernel.h"

// data[0] is 0. The race before it still has to be reported.
KERNEL void kernel(int *data) {
    data[1] = thread_number();  // RACE
    barrier();
    data[2 + thread_number()] = 5 / data[0];  // CRASH
}
