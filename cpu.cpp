// Runs the workgroups of a kernel on the processor, to try Simultas without a graphics
// card. The threads take turns: each one runs until its next barrier or atomic. The order
// only matters for kernels that use locks. For the rest shadow.h never looks at who came first.
#include "clocks.h"
#include "runtime.h"
#include "shadow.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <string>
#include <ucontext.h>
#include <vector>

// These come from the kernel's file, through kernel.h.
extern "C" void kernel(int *data);
extern "C" const int simultas_threads, simultas_size;

// The linker makes these two when a kernel has LOCAL memory.
extern "C" __attribute__((weak)) char __start_simultas_local[], __stop_simultas_local[];

namespace {

enum State { RUNNING, AT_BARRIER, FINISHED };

struct Thread {
    ucontext_t place;
    std::vector<char> stack = std::vector<char>(256 * 1024);
    int phase = 1;
    State state = RUNNING;
};

ucontext_t main_program;
std::vector<Thread> threads;
int current = 0;
std::mt19937 shuffle;
bool shuffled = false;

// How long threads may wait for each other before that counts as forever.
constexpr int MOST_TURNS = 100000;

// Room on both sides of data, so that a kernel that goes too far gets a message instead of
// a crash.
constexpr int MARGIN = 65536;
std::vector<int> room;
int *data;
std::set<std::string> outside;
std::map<simultas::Address, simultas::Shadow> memory;
simultas::Clocks clocks;
std::set<std::string> races;

const char *name(int kind) {
    const char *names[] = {"read", "write", "atomic read", "atomic change"};
    return names[kind];
}

void report(const simultas::Access &first, const simultas::Access &second) {
    std::string one = std::string(first.where) + " " + name(first.kind);
    std::string two = std::string(second.where) + " " + name(second.kind);
    std::string line = "race: " + std::min(one, two) + " and " + std::max(one, two);
    if (races.insert(line).second) {
        printf("%s (threads %d and %d)\n", line.c_str(), first.thread, second.thread);
    }
}

// Every workgroup has its own LOCAL memory at the same address, so that gets the number of
// the workgroup, and global memory gets -1.
simultas::Address find(int group, uintptr_t address) {
    bool local = address >= uintptr_t(__start_simultas_local) && address < uintptr_t(__stop_simultas_local);
    return {local ? group : -1, address};
}

void check_range(const simultas::Access &now, const void *pointer, unsigned long bytes) {
    long start = static_cast<const char *>(pointer) - reinterpret_cast<const char *>(data);
    long end = start + long(bytes);
    long size = simultas_size * long(sizeof(int)), margin = MARGIN * long(sizeof(int));
    bool near = start >= -margin && end <= size + margin;
    if (near && (start < 0 || end > size) && outside.insert(now.where).second) {
        long place = start < 0 ? (start - 3) / 4 : start / 4;
        printf("outside: %s %s at data[%ld], which has %d numbers (thread %d)\n", now.where,
               name(now.kind), place, simultas_size, now.thread);
    }
}

void run_thread() {
    kernel(data);
    threads[current].state = FINISHED;
}

void start(Thread &thread) {
    getcontext(&thread.place);
    thread.place.uc_stack.ss_sp = thread.stack.data();
    thread.place.uc_stack.ss_size = thread.stack.size();
    thread.place.uc_link = &main_program;
    makecontext(&thread.place, run_thread, 0);
}

// Stop this thread and let the others go on. It continues from here at its next turn.
void pause(State state) {
    threads[current].state = state;
    swapcontext(&threads[current].place, &main_program);
}

int count(int group, State state) {
    int found = 0;
    for (int i = group * simultas_threads; i < (group + 1) * simultas_threads; i++) {
        found += threads[i].state == state;
    }
    return found;
}

// The threads of a workgroup, by number in the first run and in any order after that. Then
// some also miss this turn, so that one thread can get far ahead of another.
std::vector<int> turn_order(int group) {
    std::vector<int> order(simultas_threads);
    std::iota(order.begin(), order.end(), group * simultas_threads);
    if (shuffled) {
        std::shuffle(order.begin(), order.end(), shuffle);
        order.resize(1 + shuffle() % order.size());
    }
    return order;
}

// Let every thread of a workgroup run until it waits at a barrier or finishes. Threads
// also take turns at every atomic, because they can wait for each other with those.
// Returns false if they still wait for each other after many turns.
bool run_phase(int group) {
    for (int turn = 0; count(group, RUNNING); turn++) {
        if (turn == MOST_TURNS) {
            return false;
        }
        for (int thread : turn_order(group)) {
            current = thread;
            if (threads[current].state == RUNNING) {
                swapcontext(&main_program, &threads[current].place);
            }
        }
    }
    return true;
}

}  // namespace

extern "C" int simultas_cpu_thread() {
    return current % simultas_threads;
}

extern "C" int simultas_cpu_group() {
    return current / simultas_threads;
}

extern "C" void simultas_cpu_barrier() {
    pause(AT_BARRIER);
}

extern "C" void __simultas_barrier() {
    threads[current].phase++;
}

extern "C" void __simultas_access(const void *pointer, unsigned long bytes, int kind, const char *where) {
    int group = current / simultas_threads;
    uintptr_t start = uintptr_t(pointer);
    if (kind & simultas::ATOMIC) {
        pause(RUNNING);
    }
    if (kind & simultas::ACQUIRE) {
        clocks.acquire(current, find(group, start));
    }
    const simultas::Clock &clock = clocks.of(current);
    simultas::Access now{current, group, threads[current].phase, kind & (simultas::WRITE | simultas::ATOMIC),
                         where, clock[current]};
    simultas::Access earlier;
    check_range(now, pointer, bytes);
    for (unsigned long i = 0; i < bytes; i++) {
        if (memory[find(group, start + i)].add(now, earlier, clock.data())) {
            report(earlier, now);
        }
    }
    if (kind & simultas::RELEASE) {
        clocks.release(current, find(group, start));
    }
}

// The workgroups run one after another, so they can use the same LOCAL memory. Returns
// false if some threads wait at a barrier that the others never reach.
bool run_group(int group) {
    int first = group * simultas_threads, last = first + simultas_threads;
    while (count(group, FINISHED) < simultas_threads) {
        if (!run_phase(group)) {
            printf("workgroup %d: threads wait for each other with atomics, and never go on\n", group);
            return false;
        }
        int finished = count(group, FINISHED), waiting = count(group, AT_BARRIER);
        if (finished && waiting) {
            printf("workgroup %d: %d threads wait at a barrier that the other %d never reach\n",
                   group, waiting, finished);
            return false;
        }
        if (waiting) {
            clocks.barrier(first, last);
        }
        for (int i = first; i < last && waiting; i++) {
            threads[i].state = RUNNING;
        }
    }
    return true;
}

int main(int count, char **words) {
    int groups = count > 1 ? std::stoi(words[1]) : 1;
    int seed = count > 2 ? std::stoi(words[2]) : 0;  // 0 means the threads go in order
    shuffled = seed != 0;
    shuffle.seed(seed);
    room.resize(simultas_size + 2 * MARGIN);
    data = room.data() + MARGIN;
    for (int i = 0; i < simultas_size; i++) {
        data[i] = i;
    }
    threads.resize(groups * simultas_threads);
    clocks = simultas::Clocks(threads.size());
    for (Thread &thread : threads) {
        start(thread);
    }
    for (int group = 0; group < groups; group++) {
        if (!run_group(group)) {
            return 2;
        }
    }
    if (races.empty()) {
        printf("no race\n");
    }
    return races.empty() && outside.empty() ? 0 : 1;
}
