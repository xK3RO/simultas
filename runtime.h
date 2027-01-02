// The functions that the pass calls from inside a kernel.
#pragma once

// Before every access to shared memory. The kind is explained in shadow.h (Kind and Order), and where is
// a file name and line, such as "blur.cpp:12".
extern "C" void __simultas_access(const void *pointer, unsigned long bytes, int kind, const char *where);

// At every fence. The order is ACQUIRE, RELEASE or both, and WORKGROUP if it is only for one.
extern "C" void __simultas_fence(int order);

// Before every barrier, with its file and line.
extern "C" void __simultas_barrier(const char *where);
