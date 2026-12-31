#include "../../kernel.h"

// Threads that write different bytes of the same number don't race.
KERNEL void kernel(int *data) {
    char *bytes = reinterpret_cast<char *>(data) + thread_number();
    __builtin_memset(bytes, 1, 1);
}
