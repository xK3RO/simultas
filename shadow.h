// The rules that decide whether two threads race.
//
// Two accesses to the same byte race when they come from different threads, at least one
// of them writes, they are not both atomic, and nothing sets their order.
//
// A barrier sets an order, but only inside one workgroup. So two threads of the same
// workgroup race only in the same phase, the time between two barriers. Threads of
// different workgroups are never in a fixed order.
//
// An atomic can also be for one workgroup only. Then it doesn't count as atomic for the
// threads of other workgroups.
//
// Nothing here uses the standard library, so the same file can be compiled for a GPU.
#pragma once

namespace simultas {

// The kind of an access is one of these, or more added together. WORKGROUP is only for
// atomics.
enum Kind { READ = 0, WRITE = 1, ATOMIC = 2, WORKGROUP = 4 };

// Added to the kind of an atomic that also sets an order, like taking or leaving a lock.
enum Order { ACQUIRE = 8, RELEASE = 16 };

// Added to the kind of an atomic that reads and writes in one step, like atomic_add.
constexpr int CHANGE = 32;

struct Access {
    int thread = 0;  // counted over all workgroups
    int group = 0;
    int phase = 0;  // 0 means empty, the first real phase is 1
    int kind = READ;
    const char *where = "";
    int time = 0;  // only used together with clocks.h
};

inline bool conflict(int first, int second, bool same_group) {
    bool writes = (first | second) & WRITE;
    bool both_atomic = first & second & ATOMIC && (same_group || !((first | second) & WORKGROUP));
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
    // An earlier access that races with this one, or nullptr.
    const Access *find(const Access &now, const int *clock) const {
        for (const Access &old : seen) {
            if (old.phase && conflict(old.kind, now.kind, old.group == now.group) &&
                unordered(old, now) && !known(old, clock)) {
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
        for (int kind = 0; kind < KINDS && !found; kind++) {
            const Access *old = recent[kind].find(now, clock);
            if (old) {
                race = *old;
                found = true;
            }
        }
        // No access is for one workgroup without being atomic, so 4 and 5 are free.
        recent[now.kind & WORKGROUP ? now.kind - 2 : now.kind].add(now);
        return found;
    }

private:
    static constexpr int KINDS = 6;
    Recent recent[KINDS];
};

}  // namespace simultas
