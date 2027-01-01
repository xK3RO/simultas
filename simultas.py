"""Look for data races in a kernel, by running it on the processor."""
import argparse
import functools
import os
import pathlib
import re
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
BUILD = HERE / "build"
CONFIG = os.environ.get("LLVM_CONFIG", "llvm-config")


@functools.cache
def config(option):
    try:
        return subprocess.run([CONFIG, option], check=True, capture_output=True, text=True).stdout.split()
    except FileNotFoundError:
        raise SystemExit(f"{CONFIG} was not found. Install LLVM's development files, and set "
                         "LLVM_CONFIG if yours has another name, such as llvm-config-18.")


def built(name):
    """Every version of LLVM needs its own copy, because they can't load each other's."""
    return BUILD / f"llvm-{config('--version')[0]}" / name


def clang():
    return f"{config('--bindir')[0]}/clang++"


def out_of_date(result, sources):
    return not result.exists() or any(s.stat().st_mtime > result.stat().st_mtime for s in sources)


def build():
    """Compile the pass and the runner, if they changed."""
    library, runner = built("simultas.so"), built("cpu.o")
    library.parent.mkdir(parents=True, exist_ok=True)
    sources = [HERE / "pass.cpp", HERE / "cpu.cpp", *HERE.glob("*.h")]
    if out_of_date(library, sources) or out_of_date(runner, sources):
        subprocess.run([clang(), *config("--cxxflags"), "-std=c++17", "-Wall", "-shared", "-fPIC",
                        "-fno-rtti", HERE / "pass.cpp", "-o", library], check=True)
        subprocess.run([clang(), "-std=c++17", "-Wall", "-O2", "-c", HERE / "cpu.cpp", "-o", runner],
                       check=True)


def compile_kernel(path, *options):
    """Compile a kernel with the checks added. Returns what the pass says it did."""
    command = [clang(), "-std=c++17", "-O1", "-g", f"-fpass-plugin={built('simultas.so')}", "-I", HERE, *options, path]
    result = subprocess.run(command, stderr=subprocess.PIPE, text=True)
    if result.returncode:
        raise SystemExit(result.stderr)
    return result.stderr


def wanted_groups(path):
    """A kernel can say how many workgroups it is for, in a comment like "// groups: 4"."""
    match = re.search(r"^// groups: (\d+)", path.read_text(), re.M)
    return int(match[1]) if match else 1


def run_orders(program, groups, orders):
    """Run it once for every order of the threads, and keep each different line once. Stops
    at a kernel that never ends."""
    worst, seen = 0, {}
    for seed in range(orders):
        result = subprocess.run([program, str(groups), str(seed)], capture_output=True, text=True)
        worst = max(worst, result.returncode, key=abs)
        for line in result.stdout.splitlines():
            seen.setdefault(re.sub(r" \([^()]*threads? [^()]*\)$", "", line), line)
        if result.returncode not in (0, 1):
            break
    if worst:
        seen.pop("no race", None)
    return worst, "".join(line + "\n" for line in seen.values())


def run(path, groups=None, settings=(), orders=10):
    """Returns the exit code (1 if something is wrong) and the output, with a line for
    everything that couldn't be checked."""
    program = BUILD / path.stem
    notes = compile_kernel(path, *settings, built("cpu.o"), "-o", program)
    unknown = [line.removeprefix("simultas: ") + "\n" for line in notes.splitlines() if "not checked" in line]
    code, output = run_orders(program, groups or wanted_groups(path), orders)
    return code, "".join(unknown) + output


def lines_in(report, name):
    """The line numbers of one file that a report mentions."""
    return [int(number) for number in re.findall(rf"{re.escape(name)}:(\d+)", report)]


def source_line(path, number):
    try:
        return pathlib.Path(path).read_text().splitlines()[int(number) - 1].strip()
    except (OSError, IndexError):
        return ""


def explain(line):
    """Show the code of each place under a line like "race: a.cpp:6 read and a.cpp:7 write"."""
    places = dict.fromkeys(re.findall(r"(\S+):(\d+)", line))
    code = [f"    {path}:{number}  {source_line(path, number)}" for path, number in places]
    return "\n".join([line, *code])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kernel", type=pathlib.Path, help="a file that uses kernel.h, like those in tests/kernels")
    parser.add_argument("--groups", type=int, help="how many workgroups to run, 1 if the file doesn't say")
    parser.add_argument("--threads", type=int, default=16, help="in each workgroup, 16 by default")
    parser.add_argument("--size", type=int, default=256, help="how many numbers data has, 256 by default")
    parser.add_argument("--orders", type=int, default=10,
                        help="how many orders of the threads to try, 10 by default")
    options = parser.parse_args()
    build()
    settings = [f"-DSIMULTAS_THREADS={options.threads}", f"-DSIMULTAS_SIZE={options.size}"]
    code, output = run(options.kernel, options.groups, settings, max(options.orders, 1))
    for line in output.splitlines():
        print(explain(line) if line.startswith(("race: ", "outside: ", "crash: ", "stuck: ", "different barriers: ")) else line)
    sys.exit(code)


if __name__ == "__main__":
    main()
