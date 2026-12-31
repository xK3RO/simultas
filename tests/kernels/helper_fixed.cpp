#include "../../kernel.h"

SHARED_CODE __attribute__((noinline)) void put(int *place, int number) {
    *place = number;
}

KERNEL void kernel(int *data) {
    int i = thread_number();
    put(&data[i], i);
}
