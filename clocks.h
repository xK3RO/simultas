// Order that comes from atomics, such as a lock. Only for the processor: it needs a number
// for every pair of threads, which is too much for a graphics card.
//
// These are vector clocks, an old idea that ThreadSanitizer uses too. Every thread has its
// own time, and remembers the latest time it knows of every other thread. A release writes
// down what a thread knows at an address, and an acquire of that address learns it.
//
// A fence does the same for the relaxed atomics around it. So a relaxed read only takes
// note of what it could learn, and an acquire fence after it learns that. A relaxed write
// writes down what the thread knew at its last release fence.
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
    explicit Clocks(int count = 0) : threads(count, Clock(count, 0)), noted(count), fenced(count) {
        for (int i = 0; i < count; i++) {
            threads[i][i] = 1;
        }
    }

    const Clock &of(int thread) const {
        return threads[thread];
    }

    void read(int thread, Address address, bool acquire) {
        learn(acquire ? threads[thread] : noted[thread], released[address]);
    }

    void write(int thread, Address address, bool release) {
        learn(released[address], release ? threads[thread] : fenced[thread]);
        threads[thread][thread] += release;
    }

    void fence(int thread, bool acquire, bool release) {
        if (acquire) {
            learn(threads[thread], noted[thread]);
        }
        if (release) {
            fenced[thread] = threads[thread];
            threads[thread][thread]++;
        }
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
    std::vector<Clock> noted;   // what relaxed reads saw, for the next acquire fence
    std::vector<Clock> fenced;  // what each thread knew at its last release fence
    std::map<Address, Clock> released;
};

}  // namespace simultas
