#include "../../kernel.h"

KERNEL void kernel(int *data) {
    int i = thread_number();
    if (i == 0) {
        data[20] = 5;
    }
    barrier();
    data[32 + i] = data[20];
}
