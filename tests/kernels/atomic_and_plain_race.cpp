#include "../../kernel.h"

// Being atomic on one side only doesn't help.
KERNEL void kernel(int *data) {
    int i = thread_number();
    if (i % 2) {
        atomic_add(&data[0], 1);  // RACE
    } else {
        data[32 + i] = data[0];  // RACE
    }
}
