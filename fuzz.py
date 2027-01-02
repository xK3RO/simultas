"""Makes random kernels, and works out their races without Simultas to compare."""
import argparse
import itertools
import random
import sys

import simultas

THREADS = 16
# How a kernel picks a place, in C++ and here. i is the thread, g the workgroup.
PLACES = {
    "i": lambda i, g: i,
    "i + 1": lambda i, g: i + 1,
    "i / 2": lambda i, g: i // 2,
    "i % 4": lambda i, g: i % 4,
    "15 - i": lambda i, g: 15 - i,
    "g * 16 + i": lambda i, g: g * 16 + i,
    "g * 16 + i / 4": lambda i, g: g * 16 + i // 4,
    "g": lambda i, g: g,
    "3": lambda i, g: 3,
}
CONDITIONS = {
    "": lambda i, g: True,
    "if (i == 0) ": lambda i, g: i == 0,
    "if (i % 2) ": lambda i, g: i % 2 == 1,
    "if (g == 0) ": lambda i, g: g == 0,
    "if (i < 8) ": lambda i, g: i < 8,
}
# The reads are added up, so that the compiler can't leave them out.
ACCESSES = {
    "read": "sum += data[{}];",
    "write": "data[{}] = i;",
    "change": "data[{}] += i + 1;",
    "atomic": "atomic_add(&data[{}], 1);",
    "workgroup atomic": "atomic_add_in_workgroup(&data[{}], 1);",
}


def make_kernel(seed):
    """Returns the number of workgroups and a list of steps. None is a barrier."""
    rng = random.Random(seed)
    steps = []
    for _ in range(rng.randint(2, 6)):
        if rng.random() < 0.3:
            steps.append(None)
        else:
            steps.append((rng.choice(list(CONDITIONS)), rng.choice(list(ACCESSES)), rng.choice(list(PLACES))))
    return rng.choice([1, 1, 2, 3]), steps


def as_code(groups, steps):
    lines = ['#include "kernel.h"', f"// groups: {groups}", "KERNEL void kernel(int *data) {",
             "    int i = thread_number(), g = group_number(), sum = 0;"]
    for step in steps:
        condition, access, place = step or ("", None, None)
        lines.append(f"    {condition}{ACCESSES[access].format(place) if step else 'barrier();'}")
    return "\n".join([*lines, "    data[200 + g * 16 + i] = sum;", "}", ""])


def accesses(groups, steps):
    """Everything the kernel does, as (line, thread, group, phase, access, place)."""
    for group, i in itertools.product(range(groups), range(THREADS)):
        phase = 0
        for line, step in enumerate(steps, start=5):
            if step is None:
                phase += 1
            elif CONDITIONS[step[0]](i, group):
                yield line, i, group, phase, step[1], PLACES[step[2]](i, group)


def race(first, second):
    _, thread, group, phase, access, place = first
    _, thread2, group2, phase2, access2, place2 = second
    kinds = {access, access2}
    ordered = group == group2 and (phase != phase2 or thread == thread2)
    both_atomic = kinds == {"atomic"} or (group == group2 and kinds <= {"atomic", "workgroup atomic"})
    return place == place2 and not ordered and kinds != {"read"} and not both_atomic


def racing_pairs(groups, steps):
    everything = list(accesses(groups, steps))
    return {
        tuple(sorted((first[0], second[0])))
        for first, second in itertools.combinations(everything, 2)
        if race(first, second)
    }


def check_seed(seed):
    """Returns what is wrong, or None. Not every racing pair has to be reported, because
    one access can race with many others and Simultas names one of them."""
    kernel = make_kernel(seed)
    path = simultas.BUILD / f"fuzz{seed}.cpp"
    path.write_text(as_code(*kernel))
    code, output = simultas.run(path)
    expected = racing_pairs(*kernel)
    if code != bool(expected):
        return f"expected {expected or 'no race'}, got:\n{output}"
    for line in output.splitlines():
        found = tuple(sorted(simultas.lines_in(line, path.name)))
        if "merged lines" in line:
            continue  # the compiler made one instruction of two lines, so there is no pair
        if expected and found not in expected:
            return f"this pair doesn't race: {line}"
    return None


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("count", type=int, nargs="?", default=100)
    count = parser.parse_args().count
    simultas.build()
    wrong = racy = 0
    for seed in range(count):
        racy += bool(racing_pairs(*make_kernel(seed)))
        problem = check_seed(seed)
        if problem:
            wrong += 1
            print(f"seed {seed}: {problem}")
    print(f"{count - wrong} of {count} random kernels are right, {racy} of them have a race")
    sys.exit(wrong > 0)
