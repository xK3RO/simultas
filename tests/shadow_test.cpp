// Compares the shadow memory, which forgets most accesses, with a slow check that
// remembers every one.
#include "../shadow.h"

#include <cstdio>
#include <random>
#include <vector>

using namespace simultas;

static bool races_with_any(const std::vector<Access> &all, const Access &now) {
    for (const Access &old : all) {
        if (old.phase == now.phase && old.thread != now.thread && conflict(old.kind, now.kind)) {
            return true;
        }
    }
    return false;
}

static bool really_races(const Access *found, const Access &now) {
    return found->phase == now.phase && found->thread != now.thread &&
           conflict(found->kind, now.kind);
}

int main() {
    std::mt19937 random(1);
    int races = 0, checks = 0;
    for (int round = 0; round < 20000; round++) {
        Shadow shadow;
        std::vector<Access> all;
        int phase = 1, threads = 1 + random() % 5, kinds = 1 + random() % 4;
        for (int step = 0; step < 30; step++) {
            phase += random() % 8 == 0;
            Access now{int(random() % threads), phase, int(random() % kinds), "here"};
            const Access *found = shadow.add(now);
            bool expected = races_with_any(all, now);
            if ((found != nullptr) != expected || (found && !really_races(found, now))) {
                printf("round %d, step %d: expected %d\n", round, step, expected);
                return 1;
            }
            all.push_back(now);
            races += expected;
            checks++;
        }
    }
    printf("%d accesses, %d races, all as expected\n", checks, races);
}
