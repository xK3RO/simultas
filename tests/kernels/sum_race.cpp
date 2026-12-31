#include "../../kernel.h"

// Two threads can read the same old total, and then one of the two additions is lost.
KERNEL void kernel(int *data) {
    data[0] += data[thread_number() + 1];  // RACE
}
