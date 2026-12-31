# Simultas

Finds data races in programs for AMD graphics cards.

A data race happens when two threads use the same memory at the same time, at least one
of them writes, and nothing sets the order. The result can change from run to run. A
graphics card runs thousands of threads, so races are easy to make and hard to spot.
Simultas is meant to say when it happens and which two lines did it.

## What works today

This is the start. `shadow.h` has the rules that decide if two threads race: two
accesses to the same byte, between the same two barriers, from different threads, with
at least one write, and not both atomic. Nothing has run on a graphics card yet.

`shadow.h` only remembers eight accesses for each byte. The test compares it with a slow
check that remembers all of them, on 600,000 random accesses:

```
mkdir -p build
clang++ -std=c++17 tests/shadow_test.cpp -o build/shadow_test && build/shadow_test
```

## Earlier work

- [iGUARD](https://github.com/csl-iisc/iGUARD-SOSP21) and HiRace find races in programs
  for NVIDIA cards.
- [Scabbard](https://github.com/LLNL/Scabbard) works on AMD cards. It finds places where
  the processor reads memory before the graphics card is done with it.
- [instrument-amdgpu-kernels](https://github.com/CRobeck/instrument-amdgpu-kernels) shows
  how to add code around the memory accesses of a program for AMD cards.

## License

[Apache 2.0](LICENSE)
