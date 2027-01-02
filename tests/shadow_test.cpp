// Compares the shadow memory, which forgets most accesses, with a slow check that
// remembers every one.
#include "../shadow.h"

#include <cstdio>
#include <random>
#include <vector>

using namespace simultas;

static bool races(const Access &old, const Access &now) {
    bool same_group = old.group == now.group;
    bool ordered = same_group && (old.phase != now.phase || old.thread == now.thread);
    return !ordered && conflict(old.kind, now.kind, same_group);
}

static bool races_with_any(const std::vector<Access> &all, const Access &now) {
    for (const Access &old : all) {
        if (races(old, now)) {
            return true;
        }
    }
    return false;
}

int main() {
    std::mt19937 random(1);
    int total = 0, checks = 0;
    for (int round = 0; round < 20000; round++) {
        Shadow shadow;
        std::vector<Access> all;
        int groups = 1 + random() % 3, threads = 1 + random() % 4, kinds = 1 + random() % 6;
        // Each workgroup passes its barriers in its own time.
        std::vector<int> phase(groups, 1);
        for (int step = 0; step < 30; step++) {
            int group = random() % groups;
            phase[group] += random() % 8 == 0;
            int thread = group * threads + random() % threads;
            int kind = random() % kinds;
            if (kind > 3) {
                kind += WORKGROUP - 2;  // these are atomic too
            }
            Access now{thread, group, phase[group], kind, "here"};
            Access race;
            bool found = shadow.add(now, race);
            bool expected = races_with_any(all, now);
            if (found != expected || (found && !races(race, now))) {
                printf("round %d, step %d: expected %d\n", round, step, expected);
                return 1;
            }
            all.push_back(now);
            total += expected;
            checks++;
        }
    }
    printf("%d accesses, %d races, all as expected\n", checks, total);
}
