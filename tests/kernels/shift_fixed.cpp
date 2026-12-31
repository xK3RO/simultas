#include "../../kernel.h"

// Every thread reads before the barrier and writes after it.
KERNEL void kernel(int *data) {
    int i = thread_number();
    int next = data[i + 1];
    barrier();
    data[i] = next;
}
