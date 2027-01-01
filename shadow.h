// The rules that decide whether two threads race.
//
// Two accesses to the same byte race when they come from different threads, at least one
// of them writes, they are not both atomic, and nothing sets their order.
//
// A barrier sets an order, but only inside one workgroup. So two threads of the same
// workgroup race only in the same phase, the time between two barriers. Threads of
// different workgroups are never in a fixed order.
//
// Nothing here uses the standard library, so the same file can be compiled for a GPU.
#pragma once

namespace simultas {

// The kind of an access is one of these, or both added together.
enum Kind { READ = 0, WRITE = 1, ATOMIC = 2 };

// Added to the kind of an atomic that also sets an order, like taking or leaving a lock.
enum Order { ACQUIRE = 4, RELEASE = 8 };

// Added to the kind of an atomic that reads and writes in one step, like atomic_add.
constexpr int CHANGE = 16;

struct Access {
    int thread = 0;  // counted over all workgroups
    int group = 0;
    int phase = 0;  // 0 means empty, the first real phase is 1
    int kind = READ;
    const char *where = "";
    int time = 0;  // only used together with clocks.h
};

inline bool conflict(int first, int second) {
    bool writes = (first | second) & WRITE;
    bool both_atomic = first & second & ATOMIC;
    return writes && !both_atomic;
}

inline bool unordered(const Access &first, const Access &second) {
    return first.group != second.group ||
           (first.phase == second.phase && first.thread != second.thread);
}

// Does the thread know that the old access is over? Its clock comes from clocks.h.
inline bool known(const Access &old, const int *clock) {
    return clock && old.time <= clock[old.thread];
}

// What is remembered about one kind of access to one byte: the first access of all, the
// latest one by another workgroup, and the latest two threads of the first workgroup.
//
// Four are enough. If two workgroups were here, one of them is not the workgroup of the
// next access. If only one was, its older phases are over, and of two threads in the
// latest phase at least one is somebody else.
//
// With a clock that isn't always true, so some races are missed when a program uses locks.
class Recent {
public:
    // An earlier access with no fixed order to this one, or nullptr.
    const Access *find(const Access &now, const int *clock) const {
        for (const Access &old : seen) {
            if (old.phase && unordered(old, now) && !known(old, clock)) {
                return &old;
            }
        }
        return nullptr;
    }

    void add(const Access &now) {
        if (!seen[FIRST].phase) {
            seen[FIRST] = now;
        }
        if (now.group != seen[FIRST].group) {
            seen[OTHER_GROUP] = now;
            return;
        }
        if (seen[LATEST].thread != now.thread) {
            seen[ALSO_LATEST] = seen[LATEST];
        }
        seen[LATEST] = now;
    }

private:
    enum { FIRST, OTHER_GROUP, LATEST, ALSO_LATEST };
    Access seen[4];
};

// What is remembered about one byte of memory.
class Shadow {
public:
    // Remember an access. If it races with an earlier one, copies that one to race and
    // returns true.
    bool add(const Access &now, Access &race, const int *clock = nullptr) {
        bool found = false;
        for (int kind = 0; kind < 4 && !found; kind++) {
            const Access *old = conflict(kind, now.kind) ? recent[kind].find(now, clock) : nullptr;
            if (old) {
                race = *old;
                found = true;
            }
        }
        recent[now.kind].add(now);
        return found;
    }

private:
    Recent recent[4];
};

}  // namespace simultas
