"""Builds Simultas and runs every kernel in tests/kernels on the processor.

A line that is part of a race is marked with // RACE, and exactly those lines have to be
reported. Each kernel is also compiled for an RX 9070 XT (gfx1201). It can't run without
the card, but the pass has to add the same number of checks there.
"""
import os
import pathlib
import re
import subprocess
import sys

CONFIG = os.environ.get("LLVM_CONFIG", "llvm-config")
BUILD = pathlib.Path("build")
AMD = ["-x", "hip", "--cuda-device-only", "--offload-arch=gfx1201", "-nogpuinc", "-nogpulib", "-S"]


def config(option):
    return subprocess.run([CONFIG, option], check=True, capture_output=True, text=True).stdout.split()


CLANG = f"{config('--bindir')[0]}/clang++"


def build_pass():
    subprocess.run([CLANG, *config("--cxxflags"), "-std=c++17", "-Wall", "-shared", "-fPIC",
                    "-fno-rtti", "pass.cpp", "-o", BUILD / "simultas.so"], check=True)
    subprocess.run([CLANG, "-std=c++17", "-Wall", "-O2", "-c", "cpu.cpp", "-o", BUILD / "cpu.o"], check=True)


def compile_kernel(path, *options):
    """Returns what the pass says it did."""
    command = [CLANG, "-std=c++17", "-O1", "-g", f"-fpass-plugin={BUILD / 'simultas.so'}", *options, path]
    return subprocess.run(command, check=True, stderr=subprocess.PIPE, text=True).stderr


def run(program):
    return subprocess.run([program], capture_output=True, text=True, timeout=60).stdout


def marked_lines(path):
    lines = path.read_text().splitlines()
    return {number for number, line in enumerate(lines, 1) if line.endswith("// RACE")}


def check(path):
    program = BUILD / path.stem
    cpu = compile_kernel(path, BUILD / "cpu.o", "-o", program)
    amd = compile_kernel(path, *AMD, "-o", BUILD / f"{path.stem}.s")
    output = run(program)
    found = {int(number) for number in re.findall(rf"{path.name}:(\d+)", output)}
    correct = found == marked_lines(path) and (found or output == "no race\n") and cpu == amd
    print(f"{'ok   ' if correct else 'WRONG'} {path.stem}")
    if not correct:
        print(output, cpu, amd, sep="\n")
    return correct


if __name__ == "__main__":
    BUILD.mkdir(exist_ok=True)
    build_pass()
    results = [check(path) for path in sorted(pathlib.Path("tests/kernels").glob("*.cpp"))]
    sys.exit(not (results and all(results)))
