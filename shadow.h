// The rules that decide whether two threads race.
//
// Between two barriers the threads of a workgroup run in no fixed order. So two
// accesses to the same byte race when they happen in the same phase (the time between
// two barriers), come from different threads, and at least one of them writes. Two
// atomic accesses never race with each other.
//
// Nothing here uses the standard library, so the same file can be compiled for a GPU.
#pragma once

namespace simultas {

// The kind of an access is one of these, or both added together.
enum Kind { READ = 0, WRITE = 1, ATOMIC = 2 };

struct Access {
    int thread = 0;
    int phase = 0;  // 0 means empty, the first real phase is 1
    int kind = READ;
    const char *where = "";
};

inline bool conflict(int first, int second) {
    bool writes = (first | second) & WRITE;
    bool both_atomic = first & second & ATOMIC;
    return writes && !both_atomic;
}

// What is remembered about one byte of memory. For each kind, the first access of this
// phase and the first one by a second thread. Two are enough: whichever thread comes
// next, at least one of them is somebody else.
class Shadow {
public:
    // Remember an access. Returns an earlier one it races with, or nullptr.
    const Access *add(const Access &now) {
        const Access *race = nullptr;
        for (int kind = 0; kind < 4 && !race; kind++) {
            if (conflict(kind, now.kind)) {
                race = other_thread(kind, now);
            }
        }
        remember(now);
        return race;
    }

private:
    Access seen[4][2];

    const Access *other_thread(int kind, const Access &now) const {
        for (const Access &old : seen[kind]) {
            if (old.phase == now.phase && old.thread != now.thread) {
                return &old;
            }
        }
        return nullptr;
    }

    void remember(const Access &now) {
        Access *slots = seen[now.kind];
        if (slots[0].phase != now.phase) {
            slots[0] = now;
        } else if (slots[0].thread != now.thread && slots[1].phase != now.phase) {
            slots[1] = now;
        }
    }
};

}  // namespace simultas
