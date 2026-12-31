#include "kernel.h"

// groups: 4
// Two threads can read the same count and both write it back plus one.
KERNEL void kernel(int *data) {
    int number = data[8 + global_number()] % 8;
    data[number] += 1;  // RACE
}
