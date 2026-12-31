// The few things a test kernel needs, for AMD cards and for cpu.cpp. This way the same
// kernel can be compiled for both, without installing ROCm.
#pragma once

constexpr int THREADS = 16;  // in each workgroup
constexpr int SIZE = 256;    // numbers in the memory that every thread shares

#ifdef __HIP__
#define KERNEL extern "C" __attribute__((global))
#define SHARED_CODE __attribute__((device))
// Memory that only one workgroup shares, like LOCAL int numbers[THREADS];
#define LOCAL static __attribute__((shared))

SHARED_CODE inline int thread_number() {
    return __builtin_amdgcn_workitem_id_x();
}

SHARED_CODE inline int group_number() {
    return __builtin_amdgcn_workgroup_id_x();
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
#define LOCAL static __attribute__((section("simultas_local")))

extern "C" int simultas_cpu_thread();
extern "C" int simultas_cpu_group();
extern "C" void simultas_cpu_barrier();

// From 0 to 15, the same in every workgroup.
inline int thread_number() {
    return simultas_cpu_thread();
}

inline int group_number() {
    return simultas_cpu_group();
}

inline void barrier() {
    simultas_cpu_barrier();
}
#endif

// Different for every thread of every workgroup.
SHARED_CODE inline int global_number() {
    return group_number() * THREADS + thread_number();
}

SHARED_CODE inline int atomic_add(int *number, int amount) {
    return __atomic_fetch_add(number, amount, __ATOMIC_RELAXED);
}
