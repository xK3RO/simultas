// Runs one workgroup of a kernel on the processor, to try Simultas without a graphics
// card. The threads take turns: each one runs until its next barrier. The order doesn't
// matter for finding races, because shadow.h never looks at who came first.
#include "kernel.h"
#include "runtime.h"
#include "shadow.h"

#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <ucontext.h>
#include <unordered_map>
#include <vector>

KERNEL void kernel(int *data);

namespace {

struct Thread {
    ucontext_t place;
    std::vector<char> stack = std::vector<char>(256 * 1024);
    int phase = 1;
    bool finished = false;
};

ucontext_t main_program;
std::vector<Thread> threads(THREADS);
int current = 0;
std::vector<int> data(SIZE);
std::unordered_map<uintptr_t, simultas::Shadow> memory;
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

void run_thread() {
    kernel(data.data());
    threads[current].finished = true;
}

void start(Thread &thread) {
    getcontext(&thread.place);
    thread.place.uc_stack.ss_sp = thread.stack.data();
    thread.place.uc_stack.ss_size = thread.stack.size();
    thread.place.uc_link = &main_program;
    makecontext(&thread.place, run_thread, 0);
}

// Let every thread run to its next barrier or its end. Returns how many finished.
int run_phase() {
    int finished = 0;
    for (current = 0; current < THREADS; current++) {
        if (!threads[current].finished) {
            swapcontext(&main_program, &threads[current].place);
        }
        finished += threads[current].finished;
    }
    return finished;
}

}  // namespace

extern "C" int simultas_cpu_thread() {
    return current;
}

extern "C" void simultas_cpu_barrier() {
    swapcontext(&threads[current].place, &main_program);
}

extern "C" void __simultas_barrier() {
    threads[current].phase++;
}

extern "C" void __simultas_access(const void *pointer, unsigned long bytes, int kind, const char *where) {
    simultas::Access now{current, threads[current].phase, kind, where};
    for (unsigned long i = 0; i < bytes; i++) {
        if (const simultas::Access *earlier = memory[uintptr_t(pointer) + i].add(now)) {
            report(*earlier, now);
        }
    }
}

int main() {
    for (int i = 0; i < SIZE; i++) {
        data[i] = i;
    }
    for (Thread &thread : threads) {
        start(thread);
    }
    int finished = 0;
    while (finished == 0) {
        finished = run_phase();
    }
    if (finished < THREADS) {
        printf("%d threads wait at a barrier that the other %d never reach\n", THREADS - finished, finished);
        return 2;
    }
    if (races.empty()) {
        printf("no race\n");
    }
    return races.empty() ? 0 : 1;
}
