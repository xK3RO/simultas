#include "../../kernel.h"

// There is a barrier, but thread 0 writes after it, while the others read.
KERNEL void kernel(int *data) {
    int i = thread_number();
    barrier();
    if (i == 0) {
        data[20] = 5;  // RACE
    }
    data[32 + i] = data[20];  // RACE
}
