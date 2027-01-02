// Runs the workgroups of a kernel on the processor, to try Simultas without a graphics
// card. The threads take turns: each one runs until its next barrier or atomic. The order
// only matters for kernels that use locks. For the rest shadow.h never looks at who came first.
#include "clocks.h"
#include "runtime.h"
#include "shadow.h"

#include <algorithm>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <string>
#include <ucontext.h>
#include <unistd.h>
#include <utility>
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
    const char *last_place = "the start";
    int scope = 0;  // WORKGROUP if the next atomic or fence is only for the workgroup
};

ucontext_t main_program;
std::vector<Thread> threads;
std::vector<std::vector<char>> local_memory;  // of every workgroup that isn't running now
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
std::set<std::pair<std::string, std::string>> different;  // barriers
std::map<simultas::Address, simultas::Shadow> memory;
simultas::Clocks clocks(0, 1);
std::set<std::string> races;

const char *name(int kind) {
    const char *names[] = {"read", "write", "atomic read", "atomic change", "", "",
                           "workgroup atomic read", "workgroup atomic change"};
    return names[kind];
}

// Such as "data[5]", or nothing for memory that has no name here.
std::string place_name(uintptr_t address) {
    long bytes = long(address) - long(uintptr_t(data));
    if (address >= uintptr_t(__start_simultas_local) && address < uintptr_t(__stop_simultas_local)) {
        return "LOCAL memory, ";
    }
    bool inside = bytes >= 0 && bytes < simultas_size * long(sizeof(int));
    return inside ? "data[" + std::to_string(bytes / long(sizeof(int))) + "], " : "";
}

void report(const simultas::Access &first, const simultas::Access &second, uintptr_t address) {
    std::string one = std::string(first.where) + " " + name(first.kind);
    std::string two = std::string(second.where) + " " + name(second.kind);
    std::string line = "race: " + std::min(one, two) + " and " + std::max(one, two);
    if (races.insert(line).second) {
        printf("%s (%sthreads %d and %d)\n", line.c_str(), place_name(address).c_str(),
               first.thread, second.thread);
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

// A crash is most often a pointer that is far outside. Say where, because the checks that
// ran before it are still right. The thread's own stack may be full, so this uses another.
void crashed(int number) {
    fflush(stdout);
    dprintf(STDOUT_FILENO, "crash: thread %d, at or after %s\n", current, threads[current].last_place);
    _exit(3);
}

void catch_crashes() {
    static char stack[64 * 1024];
    stack_t other = {};
    other.ss_sp = stack;
    other.ss_size = sizeof(stack);
    sigaltstack(&other, nullptr);
    struct sigaction action = {};
    action.sa_handler = crashed;
    action.sa_flags = SA_ONSTACK;
    for (int number : {SIGSEGV, SIGBUS, SIGFPE, SIGILL}) {
        sigaction(number, &action, nullptr);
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

// The workgroups take turns too, but they share one place for LOCAL memory. So put this
// workgroup's own copy there, and keep the one of the workgroup before it.
void use_local_memory(int group) {
    static int loaded = 0;
    size_t size = __stop_simultas_local - __start_simultas_local;
    if (size && group != loaded) {
        local_memory[loaded].assign(__start_simultas_local, __stop_simultas_local);
        local_memory[group].resize(size);
        memcpy(__start_simultas_local, local_memory[group].data(), size);
        loaded = group;
    }
}

// Let the threads of a workgroup run until each waits at a barrier, finishes, or gets to
// its next atomic.
void take_turn(int group) {
    use_local_memory(group);
    for (int thread : turn_order(group)) {
        current = thread;
        if (threads[current].state == RUNNING) {
            swapcontext(&main_program, &threads[current].place);
        }
    }
}

// All threads should wait at the same barrier. CUDA, which HIP copies, only allows that.
void check_same_barrier(int first, int last) {
    std::string expected = threads[first].last_place;
    for (int i = first + 1; i < last; i++) {
        std::string other = threads[i].last_place;
        if (other != expected && different.insert(std::minmax(expected, other)).second) {
            printf("different barriers: %s and %s (threads %d and %d)\n", expected.c_str(),
                   other.c_str(), first, i);
        }
    }
}

// Once every thread waits at the barrier, let them go on. Returns false if some threads
// can never get there.
bool pass_barrier(int group) {
    int first = group * simultas_threads, last = first + simultas_threads;
    int waiting = count(group, AT_BARRIER);
    if (!waiting || count(group, RUNNING)) {
        return true;
    }
    if (waiting < simultas_threads) {
        for (int i = first; i < last; i++) {
            if (threads[i].state == AT_BARRIER) {
                printf("stuck: %d of %d threads in workgroup %d wait at %s, the others never get there\n",
                       waiting, simultas_threads, group, threads[i].last_place);
                return false;
            }
        }
    }
    check_same_barrier(first, last);
    clocks.barrier(first, last);
    for (int i = first; i < last; i++) {
        threads[i].state = RUNNING;
    }
    return true;
}

// Returns false if the kernel never ends.
bool run_all(int groups) {
    std::vector<int> left(groups);
    std::iota(left.begin(), left.end(), 0);
    for (int turn = 0; turn < MOST_TURNS; turn++) {
        for (int group : left) {
            take_turn(group);
            if (!pass_barrier(group)) {
                return false;
            }
        }
        left.erase(std::remove_if(left.begin(), left.end(), [](int group) {
            return count(group, FINISHED) == simultas_threads;
        }), left.end());
        if (left.empty()) {
            return true;
        }
    }
    printf("stuck: threads in workgroup %d wait for each other with atomics, and never go on\n", left[0]);
    return false;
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

extern "C" void simultas_cpu_in_workgroup() {
    threads[current].scope = simultas::WORKGROUP;
}

extern "C" void __simultas_barrier(const char *where) {
    threads[current].phase++;
    threads[current].last_place = where;
}

extern "C" void __simultas_fence(int order) {
    order |= std::exchange(threads[current].scope, 0);
    clocks.fence(current, order & simultas::ACQUIRE, order & simultas::RELEASE,
                 order & simultas::WORKGROUP);
}

extern "C" void __simultas_access(const void *pointer, unsigned long bytes, int kind, const char *where) {
    int group = current / simultas_threads;
    uintptr_t start = uintptr_t(pointer);
    if (kind & simultas::ATOMIC) {
        kind |= std::exchange(threads[current].scope, 0);
        pause(RUNNING);
    }
    bool atomic = kind & simultas::ATOMIC, writes = kind & simultas::WRITE;
    bool in_group = kind & simultas::WORKGROUP;
    if (atomic && (!writes || kind & simultas::CHANGE)) {
        clocks.read(current, find(group, start), kind & simultas::ACQUIRE, in_group);
    }
    const simultas::Clock &clock = clocks.of(current);
    simultas::Access now{current, group, threads[current].phase,
                         kind & (simultas::WRITE | simultas::ATOMIC | simultas::WORKGROUP), where,
                         clock[current]};
    simultas::Access earlier;
    threads[current].last_place = where;
    check_range(now, pointer, bytes);
    for (unsigned long i = 0; i < bytes; i++) {
        if (memory[find(group, start + i)].add(now, earlier, clock.data())) {
            report(earlier, now, start + i);
        }
    }
    if (atomic && writes) {
        clocks.write(current, find(group, start), kind & simultas::RELEASE, in_group);
    }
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
    clocks = simultas::Clocks(threads.size(), simultas_threads);
    for (Thread &thread : threads) {
        start(thread);
    }
    local_memory.resize(groups);
    catch_crashes();
    if (!run_all(groups)) {
        return 2;
    }
    if (races.empty()) {
        printf("no race\n");
    }
    return races.empty() && outside.empty() && different.empty() ? 0 : 1;
}
