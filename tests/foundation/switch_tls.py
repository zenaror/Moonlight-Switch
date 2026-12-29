"""Check the Switch 1 GameStream error paths in the linked, unstripped ELF."""

import re
import subprocess
import sys


def run(tool, *args):
    return subprocess.check_output(["aarch64-none-elf-" + tool, *args], text=True)


def check(elf):
    symbols = run("nm", "-g", "--defined-only", elf).splitlines()
    functions = [s.split()[2] for s in symbols if " T " in s]

    def disassemble(prefix):
        candidates = [s for s in functions if s.startswith(prefix) and "." not in s]
        if len(candidates) != 1:
            raise SystemExit(f"Expected one {prefix} function, found {len(candidates)}")
        return run("objdump", "--disassemble=" + candidates[0], elf)

    errors = []
    for name in ("gs_set_error", "gs_error"):
        code = disassemble(f"_Z{len(name)}{name}")
        if re.search(r"\btpidr_el0\b", code, re.I):
            errors.append(f"{name} reads TPIDR_EL0 directly")
        for target in ("__aarch64_read_tp", "__cxa_thread_atexit"):
            if f"<{target}>" not in code:
                errors.append(f"{name} lacks a call to {target}")
    if not re.search(r"\btpidrro_el0\b", disassemble("__aarch64_read_tp"), re.I):
        errors.append("Thread pointer helper does not use TPIDRRO_EL0")
    if errors:
        raise SystemExit("\n".join(errors))
    print("PASS Switch 1 thread pointer and GameStream error destructor registration")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: switch_tls.py path/to/Moonlight.elf")
    check(sys.argv[1])
