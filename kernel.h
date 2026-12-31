// The few things a test kernel needs, for AMD cards and for cpu.cpp. This way the same
// kernel can be compiled for both, without installing ROCm.
#pragma once

constexpr int THREADS = 16;  // in the workgroup
constexpr int SIZE = 64;     // numbers in the memory that every thread shares

#ifdef __HIP__
#define KERNEL extern "C" __attribute__((global))
#define SHARED_CODE __attribute__((device))

SHARED_CODE inline int thread_number() {
    return __builtin_amdgcn_workitem_id_x();
}

// The same three steps as __syncthreads() in HIP.
SHARED_CODE inline void barrier() {
    __builtin_amdgcn_fence(__ATOMIC_RELEASE, "workgroup");
    __builtin_amdgcn_s_barrier();
    __builtin_amdgcn_fence(__ATOMIC_ACQUIRE, "workgroup");
}
#else
#define KERNEL extern "C"
#define SHARED_CODE

extern "C" int simultas_cpu_thread();
extern "C" void simultas_cpu_barrier();

inline int thread_number() {
    return simultas_cpu_thread();
}

inline void barrier() {
    simultas_cpu_barrier();
}
#endif

SHARED_CODE inline int atomic_add(int *number, int amount) {
    return __atomic_fetch_add(number, amount, __ATOMIC_RELAXED);
}
