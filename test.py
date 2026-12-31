"""Runs every kernel in tests/kernels on the processor.

A line that is part of a race is marked with // RACE, and exactly those lines have to be
reported. Each kernel is also compiled for an RX 9070 XT (gfx1201). It can't run without
the card, but the pass has to add the same number of checks there.
"""
import re
import sys

import simultas

AMD = ["-x", "hip", "--cuda-device-only", "--offload-arch=gfx1201", "-nogpuinc", "-nogpulib", "-S"]


def marked_lines(path):
    lines = path.read_text().splitlines()
    return {number for number, line in enumerate(lines, 1) if line.endswith("// RACE")}


def check(path):
    code, output = simultas.run(path)
    found = {int(number) for number in re.findall(rf"{path.name}:(\d+)", output)}
    expected = marked_lines(path)
    cpu = simultas.compile_kernel(path, "-S", "-o", "/dev/null")
    amd = simultas.compile_kernel(path, *AMD, "-o", simultas.BUILD / f"{path.stem}.s")
    correct = found == expected and code == bool(expected) and cpu == amd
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
