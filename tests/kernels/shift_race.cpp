#include "../../kernel.h"

// Each thread copies its neighbor's number while the neighbor changes it.
KERNEL void kernel(int *data) {
    int i = thread_number();
    int next = data[i + 1];  // RACE
    data[i] = next;  // RACE
}
