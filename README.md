# Simultas

Finds data races in programs for AMD graphics cards.

A data race happens when two threads use the same memory at the same time, at least one
of them writes, and nothing sets the order. The result can change from run to run. A
graphics card runs thousands of threads, so races are easy to make and hard to spot.
Simultas is meant to say when it happens and which two lines did it.

## What works today

This is an early version, and **it has not run on a graphics card yet**. The checks can be
added to a program for one, but the part that keeps track of memory on the card is
missing. For now it finds races in small test kernels that run on the processor:

```
$ python3 simultas.py tests/kernels/shift_race.cpp
race: tests/kernels/shift_race.cpp:6 read and tests/kernels/shift_race.cpp:7 write (data[1], threads 0 and 1)
    tests/kernels/shift_race.cpp:6  int next = data[i + 1];
    tests/kernels/shift_race.cpp:7  data[i] = next;
```

You can check a kernel of your own the same way. Include `kernel.h`, which has the few
functions a kernel can use, and name it `kernel` like the ones in `tests/kernels`.

The kernels in `tests/kernels` come in pairs, one with a race and one with the race
fixed. Simultas reports exactly the lines of each race, and nothing for the fixed ones.
When the compiler merged two lines into one instruction, it can only say in which kernel.

It knows about barriers, atomics, workgroups, global memory, and the local memory that
one workgroup shares (`LOCAL` in `kernel.h`, `__shared__` in HIP). It also
knows that an atomic can be a lock, or a sign that some data is ready, if it uses acquire
and release, or has a fence next to it. For those kernels the order in which the threads run matters, so it runs each
kernel in 10 different orders. More (`--orders 100`) can find races that need a rare one.

Atomics and fences can be for one workgroup only, like HIP's
`__HIP_MEMORY_SCOPE_WORKGROUP`. Simultas reports when threads of two workgroups rely on one.

A kernel runs as one workgroup of 16 threads. To use more, put a line like `// groups: 4`
in the file or add `--groups 4`. `--threads` sets the threads in each workgroup, and
`--size` how many numbers `data` has. A barrier only waits for its own workgroup, so many
kernels that are fine in one workgroup have a race in two.

A read or write past either end of `data` is reported as `outside`,
and a crash is reported with its line. A barrier that only some threads reach is reported as
`stuck`, or as `different barriers` when the rest wait at another one.

Functions from other files and assembly have no checks in them, so Simultas prints
`not checked` with their line. Then "no race" only counts for the rest.

## How it works

1. `pass.cpp` is a pass for the LLVM compiler. It adds a call before every read and
   write of memory that threads can share, and before every barrier.
2. `shadow.h` has the rules. Two accesses race when they touch the same byte, come from
   different threads, at least one of them writes, they are not both atomic, and no
   barrier of their workgroup is between them. It remembers only 24 accesses for each
   byte.
3. `cpu.cpp` runs the threads of a kernel one after another, up to the next barrier.
   That is enough to find a race even if this run got the right answer, because the
   rules don't look at which thread came first.

## Testing it

You need Linux, Python 3 and LLVM with its development files. On Ubuntu 24.04 those are
`clang-18` and `llvm-18-dev`. LLVM 18 to 22 work, tested on Ubuntu 24.04 and 26.04.

```
export LLVM_CONFIG=llvm-config-18
python3 test.py
clang++-18 -std=c++17 tests/shadow_test.cpp -o build/shadow_test && build/shadow_test
```

The first test runs the kernels on the processor. It also compiles each one for an RX 9070
XT, with the checks added, but it can't run those. ROCm isn't needed.

`fuzz.py` makes random kernels, works out by itself which lines race, and compares. All of
the first 400 are right:

```
python3 fuzz.py 400
```

The test of `shadow.h` compares it with a slow check that remembers every access, on
600,000 random accesses.

## Earlier work

- [iGUARD](https://github.com/csl-iisc/iGUARD-SOSP21) and HiRace find races in programs
  for NVIDIA cards.
- [Scabbard](https://github.com/LLNL/Scabbard) works on AMD cards. It finds places where
  the processor reads memory before the graphics card is done with it.
- [instrument-amdgpu-kernels](https://github.com/CRobeck/instrument-amdgpu-kernels) shows
  how to add code around the memory accesses of a program for AMD cards.

- [ThreadSanitizer](https://clang.llvm.org/docs/ThreadSanitizer.html) finds races in
  programs for the processor. `clocks.h` uses its way to follow locks.

## License

[Apache 2.0](LICENSE)
