// Order that comes from atomics, such as a lock. Only for the processor: it needs a number
// for every pair of threads, which is too much for a graphics card.
//
// These are vector clocks, an old idea that ThreadSanitizer uses too. Every thread has its
// own time, and remembers the latest time it knows of every other thread. A release writes
// down what a thread knows at an address, and an acquire of that address learns it.
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace simultas {

using Clock = std::vector<int>;
using Address = std::pair<int, uintptr_t>;  // the workgroup for local memory or -1, and where

class Clocks {
public:
    explicit Clocks(int count = 0) : threads(count, Clock(count, 0)) {
        for (int i = 0; i < count; i++) {
            threads[i][i] = 1;
        }
    }

    const Clock &of(int thread) const {
        return threads[thread];
    }

    void acquire(int thread, Address address) {
        learn(threads[thread], released[address]);
    }

    void release(int thread, Address address) {
        learn(released[address], threads[thread]);
        threads[thread][thread]++;
    }

    // Everything before a barrier comes before everything after it.
    void barrier(int first, int last) {
        Clock all;
        for (int i = first; i < last; i++) {
            learn(all, threads[i]);
        }
        for (int i = first; i < last; i++) {
            threads[i] = all;
            threads[i][i]++;
        }
    }

private:
    static void learn(Clock &one, const Clock &other) {
        one.resize(std::max(one.size(), other.size()));
        for (size_t i = 0; i < other.size(); i++) {
            one[i] = std::max(one[i], other[i]);
        }
    }

    std::vector<Clock> threads;
    std::map<Address, Clock> released;
};

}  // namespace simultas
