#include "../../kernel.h"

// Each thread writes two bytes, so it also writes the first byte of the next thread.
KERNEL void kernel(int *data) {
    char *bytes = reinterpret_cast<char *>(data) + thread_number();
    __builtin_memset(bytes, 1, 2);  // RACE
}
