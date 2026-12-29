#!/usr/bin/env python3
"""
check_ram.py - checks that the interrupt routines of the firmware call nothing in flash

All functions of the firmware with __not_in_flash_func (sections .time_critical.* from the objects of the sketch)
and everything they call directly or indirectly must be in RAM: in an interrupt, a branch into flash (or into a
"veneer" leading there) would wait for the flash cache shared with core 0 and stops completely during flash writes.
See CLAUDE.md ("Interrupt code lives in RAM").

Call (after compiling with --build-path <folder>):
    python tools/check_ram.py <folder> [--objdump <path>]

Without --objdump, arm-none-eabi-objdump is searched in PATH or in the Arduino package folder.
Return value 0 = fine, 1 = call into flash found, 2 = usage/file error.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys

RAM_START, RAM_END = 0x20000000, 0x20082000       # SRAM 0..9 of the RP2350 (520 KB)
FLASH_START, FLASH_END = 0x10000000, 0x12000000   # XIP window

# Direct branches with a target address: bl, b.w, b<cond>.w, b, b<cond>, cbz/cbnz (harmless inside the function)
BRANCH = re.compile(r"^\s*([0-9a-f]+):\s+(?:[0-9a-f]{4}\s?){1,2}\s+(bl|blx|b(?:\.w|\.n)?|b[a-z]{2}(?:\.w|\.n)?|cbn?z)\s+"
                    r"(?:r\d+,\s*)?([0-9a-f]+)\s+<([^>]+)>")
FUNCTION = re.compile(r"^([0-9a-f]{8}) <([^>]+)>:$")


def find_objdump(given):
    if given:
        return given
    p = shutil.which("arm-none-eabi-objdump")
    if p:
        return p
    bases = [os.path.expanduser("~/.arduino15"),
             os.path.join(os.environ.get("LOCALAPPDATA", ""), "Arduino15"),
             os.path.expanduser("~/Library/Arduino15")]
    for b in bases:
        found = sorted(glob.glob(os.path.join(b, "packages", "rp2040", "tools", "pqt-gcc", "*", "bin",
                                                "arm-none-eabi-objdump*")))
        if found:
            return found[-1]
    return None


def roots_from_map(map_file):
    """Start addresses of the .time_critical sections from the objects of the sketch."""
    roots = []
    lines = open(map_file, encoding="utf-8", errors="replace").read().splitlines()
    for i, z in enumerate(lines):
        m = re.match(r"^ (\.time_critical\.\S+)\s*(?:(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+(\S.*))?$", z)
        if not m:
            continue
        name, addr, size, obj = m.groups()
        if addr is None and i + 1 < len(lines):   # long names: address in the next line
            m2 = re.match(r"^\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+(\S.*)$", lines[i + 1])
            if not m2:
                continue
            addr, size, obj = m2.groups()
        if int(size, 16) == 0:
            continue
        path = obj.replace("\\", "/")
        if "/sketch/" in path:
            roots.append((int(addr, 16), name[len(".time_critical."):]))
    return roots


def main():
    ap = argparse.ArgumentParser(description="check interrupt routines for calls into flash")
    ap.add_argument("folder", help="build folder (--build-path of arduino-cli)")
    ap.add_argument("--objdump", help="path of arm-none-eabi-objdump")
    a = ap.parse_args()

    elf = glob.glob(os.path.join(a.folder, "*.elf"))
    map_files = glob.glob(os.path.join(a.folder, "*.map"))
    if not elf or not map_files:
        print(f"ERROR: no .elf/.map file in {a.folder}")
        return 2
    od = find_objdump(a.objdump)
    if not od:
        print("ERROR: arm-none-eabi-objdump not found (use --objdump)")
        return 2

    roots = roots_from_map(map_files[0])
    if not roots:
        print("ERROR: no .time_critical sections of the sketch found in the map file")
        return 2

    text = subprocess.run([od, "-d", elf[0]], capture_output=True, text=True, check=True).stdout

    # functions in RAM with their branches
    functions = {}      # start -> (name, [(address, instruction, target, target name)])
    current = None
    for z in text.splitlines():
        m = FUNCTION.match(z)
        if m:
            start = int(m.group(1), 16)
            current = start if RAM_START <= start < RAM_END else None
            if current is not None:
                functions[current] = (m.group(2), [])
            continue
        if current is None:
            continue
        s = BRANCH.match(z)
        if s:
            functions[current][1].append((int(s.group(1), 16), s.group(2), int(s.group(3), 16), s.group(4)))

    starts = sorted(functions)

    def function_of(addr):
        lo, hi = 0, len(starts) - 1
        best = None
        while lo <= hi:
            mid = (lo + hi) // 2
            if starts[mid] <= addr:
                best = starts[mid]
                lo = mid + 1
            else:
                hi = mid - 1
        return best

    errors = []
    visited = set()
    pending = []
    for addr, name in roots:
        f = function_of(addr)
        if f is None:
            print(f"ERROR: function of {name} (0x{addr:08x}) not in the disassembly")
            return 2
        pending.append((f, name))

    while pending:
        f, trail = pending.pop()
        if f in visited:
            continue
        visited.add(f)
        name, branches = functions[f]
        for addr, instruction, target, target_name in branches:
            if "veneer" in target_name or FLASH_START <= target < FLASH_END:
                errors.append(f"  {trail}: {name} @0x{addr:08x}: {instruction} -> {target_name} (Flash)")
            elif RAM_START <= target < RAM_END:
                target_fn = function_of(target)
                if target_fn is not None and target_fn != f:
                    pending.append((target_fn, f"{trail} -> {functions[target_fn][0]}"))

    print(f"Interrupt routines in RAM: {len(roots)} roots, {len(visited)} functions checked")
    for _, name in roots:
        print(f"  {name}")
    if errors:
        print("ERROR: calls into flash from interrupt code:")
        print("\n".join(errors))
        return 1
    print("OK: no call into flash")
    return 0


if __name__ == "__main__":
    sys.exit(main())
