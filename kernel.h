// The few things a test kernel needs, for AMD cards and for cpu.cpp. This way the same
// kernel can be compiled for both, without installing ROCm.
#pragma once

#ifndef SIMULTAS_THREADS
#define SIMULTAS_THREADS 16
#endif
#ifndef SIMULTAS_SIZE
#define SIMULTAS_SIZE 256
#endif

constexpr int THREADS = SIMULTAS_THREADS;  // in each workgroup
constexpr int SIZE = SIMULTAS_SIZE;        // numbers in the memory that every thread shares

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

// Tells cpu.cpp, which is compiled before the kernel. Weak, so more files can include this.
extern "C" __attribute__((weak)) const int simultas_threads = THREADS;
extern "C" __attribute__((weak)) const int simultas_size = SIZE;

// From 0 to THREADS - 1, the same in every workgroup.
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

// Atomics and fences that only count inside the thread's own workgroup, which can be faster. HIP has
// them as __hip_atomic_fetch_add and others with __HIP_MEMORY_SCOPE_WORKGROUP.
#ifdef __HIP__
template <int ORDER = __ATOMIC_RELAXED>
SHARED_CODE inline int atomic_add_in_workgroup(int *number, int amount) {
    return __scoped_atomic_fetch_add(number, amount, ORDER, __MEMORY_SCOPE_WRKGRP);
}

template <int ORDER = __ATOMIC_RELAXED>
SHARED_CODE inline int atomic_swap_in_workgroup(int *number, int value) {
    return __scoped_atomic_exchange_n(number, value, ORDER, __MEMORY_SCOPE_WRKGRP);
}

SHARED_CODE inline void release_fence_in_workgroup() {
    __builtin_amdgcn_fence(__ATOMIC_RELEASE, "workgroup");
}
#else
// The processor has no such atomics, so this tells cpu.cpp that the next atomic or
// fence is meant to be for one workgroup.
extern "C" void simultas_cpu_in_workgroup();

template <int ORDER = __ATOMIC_RELAXED>
inline int atomic_add_in_workgroup(int *number, int amount) {
    simultas_cpu_in_workgroup();
    return __atomic_fetch_add(number, amount, ORDER);
}

template <int ORDER = __ATOMIC_RELAXED>
inline int atomic_swap_in_workgroup(int *number, int value) {
    simultas_cpu_in_workgroup();
    return __atomic_exchange_n(number, value, ORDER);
}

inline void release_fence_in_workgroup() {
    simultas_cpu_in_workgroup();
    __atomic_thread_fence(__ATOMIC_RELEASE);
}
#endif

// Different for every thread of every workgroup.
SHARED_CODE inline int global_number() {
    return group_number() * THREADS + thread_number();
}

SHARED_CODE inline int atomic_add(int *number, int amount) {
    return __atomic_fetch_add(number, amount, __ATOMIC_RELAXED);
}
