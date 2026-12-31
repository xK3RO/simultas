#include "kernel.h"

// Assembly can do anything to memory, so Simultas has to say that it didn't check it.
KERNEL void kernel(int *data) {
    data[thread_number()] = 1;
    asm volatile("" : : : "memory");  // UNKNOWN
}
