#include "kernel.h"

// Nothing goes wrong as long as thread 0 is fast. Only a slow thread 0 shows the race.
KERNEL void kernel(int *data) {
    if (thread_number() == 0) {
        data[1] = 7;  // RACE
        __atomic_store_n(&data[0], 1, __ATOMIC_RELEASE);
    } else if (!__atomic_load_n(&data[0], __ATOMIC_ACQUIRE)) {
        data[thread_number() + 1] = data[1];  // RACE
    }
}
