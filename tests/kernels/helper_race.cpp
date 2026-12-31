#include "../../kernel.h"

// The race is in a function that the kernel calls.
SHARED_CODE __attribute__((noinline)) void put(int *place, int number) {
    *place = number;  // RACE
}

KERNEL void kernel(int *data) {
    int i = thread_number();
    put(&data[i / 2], i);
}
