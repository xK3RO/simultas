#include "kernel.h"

// Makes every number the sum of all numbers up to it. Each round reads one array and
// writes the other, so nobody reads what is being written.
KERNEL void kernel(int *data) {
    int i = thread_number();
    int *from = data, *to = data + THREADS;
    for (int step = 1; step < THREADS; step *= 2) {
        to[i] = i >= step ? from[i] + from[i - step] : from[i];
        barrier();
        int *old = from;
        from = to;
        to = old;
    }
}
