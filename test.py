"""Builds Simultas and runs every kernel in tests/kernels on the processor.

A line that is part of a race is marked with // RACE, and exactly those lines have to be
reported.
"""
import os
import pathlib
import re
import subprocess
import sys

CONFIG = os.environ.get("LLVM_CONFIG", "llvm-config")
BUILD = pathlib.Path("build")


def config(option):
    return subprocess.run([CONFIG, option], check=True, capture_output=True, text=True).stdout.split()


CLANG = f"{config('--bindir')[0]}/clang++"


def build_pass():
    subprocess.run([CLANG, *config("--cxxflags"), "-std=c++17", "-Wall", "-shared", "-fPIC",
                    "-fno-rtti", "pass.cpp", "-o", BUILD / "simultas.so"], check=True)
    subprocess.run([CLANG, "-std=c++17", "-Wall", "-O2", "-c", "cpu.cpp", "-o", BUILD / "cpu.o"], check=True)


def run_on_cpu(path):
    program = BUILD / path.stem
    subprocess.run([CLANG, "-std=c++17", "-O1", "-g", f"-fpass-plugin={BUILD / 'simultas.so'}",
                    path, BUILD / "cpu.o", "-o", program], check=True, stderr=subprocess.DEVNULL)
    return subprocess.run([program], capture_output=True, text=True, timeout=60).stdout


def marked_lines(path):
    lines = path.read_text().splitlines()
    return {number for number, line in enumerate(lines, 1) if line.endswith("// RACE")}


def check(path):
    output = run_on_cpu(path)
    found = {int(number) for number in re.findall(rf"{path.name}:(\d+)", output)}
    correct = found == marked_lines(path) and (found or output == "no race\n")
    print(f"{'ok   ' if correct else 'WRONG'} {path.stem}")
    if not correct:
        print(output)
    return correct


if __name__ == "__main__":
    BUILD.mkdir(exist_ok=True)
    build_pass()
    results = [check(path) for path in sorted(pathlib.Path("tests/kernels").glob("*.cpp"))]
    sys.exit(not (results and all(results)))
