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
//
// An atomic or a fence can be for one workgroup only. So everything is written down twice:
// for all threads, and for those of the thread's own workgroup. A release for one workgroup
// leaves out the first, and an acquire for one workgroup only learns the second.
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace simultas {

using Clock = std::vector<int>;
using Address = std::pair<int, uintptr_t>;  // the workgroup for local memory or -1, and where

// What is written down for all threads, and for one workgroup.
struct Notes {
    Clock all, group;
};

class Clocks {
public:
    Clocks(int count, int group_size)
        : group_size(group_size), threads(count, Clock(count, 0)), noted(count), fenced(count) {
        for (int i = 0; i < count; i++) {
            threads[i][i] = 1;
        }
    }

    const Clock &of(int thread) const {
        return threads[thread];
    }

    void read(int thread, Address address, bool acquire, bool in_group) {
        const Clock &group = released[{address, thread / group_size}];
        learn(acquire ? threads[thread] : noted[thread].group, group);
        if (!in_group) {
            learn(acquire ? threads[thread] : noted[thread].all, released[{address, ALL}]);
        }
    }

    void write(int thread, Address address, bool release, bool in_group) {
        learn(released[{address, thread / group_size}], release ? threads[thread] : fenced[thread].group);
        if (!in_group) {
            learn(released[{address, ALL}], release ? threads[thread] : fenced[thread].all);
        }
        threads[thread][thread] += release;
    }

    void fence(int thread, bool acquire, bool release, bool in_group) {
        if (acquire) {
            learn(threads[thread], noted[thread].group);
            if (!in_group) {
                learn(threads[thread], noted[thread].all);
            }
        }
        if (release) {
            fenced[thread].group = threads[thread];
            if (!in_group) {
                fenced[thread].all = threads[thread];
            }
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

    static constexpr int ALL = -1;
    int group_size;
    std::vector<Clock> threads;
    std::vector<Notes> noted;   // what relaxed reads saw, for the next acquire fence
    std::vector<Notes> fenced;  // what each thread knew at its last release fence
    std::map<std::pair<Address, int>, Clock> released;  // for a workgroup, or for ALL
};

}  // namespace simultas
