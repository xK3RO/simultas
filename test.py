"""Runs every kernel in tests/kernels on the processor.

Exactly the lines with these marks have to be reported:

// RACE     is part of a race
// UNKNOWN  can't be checked
// OUTSIDE  goes past the end of the memory
// CRASH    stops the program
// STUCK    is a barrier that some threads never reach
// BARRIER  is a barrier where only some threads wait, while the others wait at another

Each kernel is also compiled for an RX 9070 XT (gfx1201). It can't run without the card, but
the pass has to add the same number of checks there.
"""
import sys

import simultas

AMD = ["-x", "hip", "--cuda-device-only", "--offload-arch=gfx1201", "-nogpuinc", "-nogpulib", "-S"]


def marked_lines(path, mark):
    lines = path.read_text().splitlines()
    return {number for number, line in enumerate(lines, 1) if line.endswith(f"// {mark}")}


def reported_lines(path, output, start):
    lines = [line for line in output.splitlines() if line.startswith(start)]
    return set(simultas.lines_in("\n".join(lines), path.name))


def check(path):
    code, output = simultas.run(path)
    races = marked_lines(path, "RACE")
    outside = marked_lines(path, "OUTSIDE")
    crash, stuck = marked_lines(path, "CRASH"), marked_lines(path, "STUCK")
    different = marked_lines(path, "BARRIER")
    right = (reported_lines(path, output, "race") == races
             and reported_lines(path, output, "outside") == outside
             and reported_lines(path, output, "crash") == crash
             and reported_lines(path, output, "stuck") == stuck
             and reported_lines(path, output, "different") == different
             and reported_lines(path, output, "not checked") == marked_lines(path, "UNKNOWN"))
    cpu = simultas.compile_kernel(path, "-S", "-o", "/dev/null")
    amd = simultas.compile_kernel(path, *AMD, "-o", simultas.BUILD / f"{path.stem}.s")
    correct = right and code == (3 if crash else 2 if stuck else bool(races or outside or different)) and cpu == amd
    print(f"{'ok   ' if correct else 'WRONG'} {path.stem}", flush=True)
    if not correct:
        print(output, cpu, amd, sep="\n")
    return correct


if __name__ == "__main__":
    simultas.build()
    kernels = sorted((simultas.HERE / "tests/kernels").glob("*.cpp"))
    results = [check(path) for path in kernels]
    print(f"{sum(results)} of {len(results)} kernels are right")
    sys.exit(not (results and all(results)))
