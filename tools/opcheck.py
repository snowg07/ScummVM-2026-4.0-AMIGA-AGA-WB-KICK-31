#!/usr/bin/env python3
"""Checks that an AmigaOS m68k executable only uses instructions available on
a stock 68020/68EC020 without FPU/MMU: no FPU (F-line coprocessor 1), no MMU
(pmove, pflush, ptest...), no 68040/060 only instructions (move16, cinv,
cpush) and no privileged movec.

Only the code of function symbols is examined (from the unstripped
executable): tables and vtables stored in the code hunk would otherwise
disassemble into random "instructions".

Usage: python3 -I opcheck.py scummvm [--objdump m68k-amigaos-objdump] [--nm m68k-amigaos-nm]
Exit code 0 when clean (allowed exceptions are listed with their reason).
"""
import argparse
import re
import subprocess
import sys

FORBIDDEN = re.compile(r"^(f[a-z]+|move16|cinv[a-z]*|cpush[a-z]*|pflush[a-z]*|pmove[a-z]*|ptest[a-z]*|pload[a-z]*|movec|plpa[a-z]*)$")

# Instructions that are present but provably never executed on a CPU
# without FPU: libnix only touches the FPU after testing AttnFlags.
ALLOWED = {
    "__initlibraries": "libnix startup: fmove to fpcr/fpsr only if SysBase->AttnFlags has AFF_68881 (btst #4)",
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("--objdump", default="m68k-amigaos-objdump")
    ap.add_argument("--nm", default="m68k-amigaos-nm")
    ap.add_argument("--objcopy", default="m68k-amigaos-objcopy")
    args = ap.parse_args()

    # Raw bytes of the code (addresses as in the disassembly: hunk at 0), to
    # recognise tables of absolute code addresses (computed goto tables)
    import os
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        raw = os.path.join(tmp, "text.bin")
        subprocess.run([args.objcopy, "-O", "binary", "--only-section=.text", args.exe, raw], check=True)
        with open(raw, "rb") as f:
            codebytes = f.read()

    # Function symbols with their extent (next symbol address)
    nm = subprocess.run([args.nm, "--defined-only", "--numeric-sort", args.exe],
                        capture_output=True, text=True, check=True).stdout
    syms = []
    for line in nm.splitlines():
        parts = line.split(" ", 2)
        if len(parts) == 3:
            syms.append((int(parts[0], 16), parts[1], parts[2]))
    dis = subprocess.run([args.objdump, "-d", "-m", "m68k:68020", "--no-show-raw-insn", args.exe],
                         capture_output=True, text=True, check=True).stdout

    # In hunk executables read-only data (vtables, tables) lives in the code
    # hunk with "T" symbols too. Functions are: C++ symbols demangling to a
    # signature, or C symbols that are the target of a jsr/bsr.
    call_targets = set(int(m.group(1), 16) for m in
                       re.finditer(r"\b(?:jsr|bsr[a-z.]*|jmp)\s+([0-9a-f]+) <", dis))
    names = [n for _, t, n in syms if t in "Tt"]
    demangled = subprocess.run(["c++filt"], input="\n".join(n[1:] if n.startswith("__Z") else n for n in names),
                               capture_output=True, text=True).stdout.splitlines()
    pretty = dict(zip(names, demangled))
    functions = []
    for i, (addr, typ, name) in enumerate(syms):
        if typ not in "Tt":
            continue
        mangled = name.startswith("__Z")
        if mangled and "(" not in pretty.get(name, ""):
            continue    # vtable, typeinfo or other data
        if not mangled and addr not in call_targets:
            continue    # C data (tables) or unreferenced code
        end = next((a for a, _, _ in syms[i + 1:] if a > addr), addr + 0x1000)
        functions.append((addr, end, name))
    insn = re.compile(r"^\s+([0-9a-f]+):\s+([a-z0-9.]+)")
    code = {}
    for line in dis.splitlines():
        m = insn.match(line)
        if m:
            code[int(m.group(1), 16)] = (m.group(2).split(".")[0], line.strip())

    # objdump also lists undecodable words as ".short"/".byte": keep them to
    # recognise data islands (switch jump tables, constant tables) that gcc
    # places inside functions and that a linear sweep decodes as garbage
    data = re.compile(r"^\s+([0-9a-f]+):\s+(\.short|\.byte|\.long)")
    for line in dis.splitlines():
        m = data.match(line)
        if m:
            code[int(m.group(1), 16)] = (".data", line.strip())

    addrs = sorted(code)
    import bisect
    FLOW_END = re.compile(r"^(rts|rte|rtd|jmp|bra[a-z]*)$")

    func_starts = set(start for start, _, _ in functions)

    def long_at(q):
        return int.from_bytes(codebytes[q:q + 4], "big") if 0 <= q and q + 4 <= len(codebytes) else -1

    def in_address_table(addr):
        # the word completes a pointer into the code, and within 96 bytes
        # there are at least two more pointers to function starts or two more
        # copies of the same pointer: a table of structs with a function
        # pointer (e.g. Graphics::getFastBlitFunc(), whose static blitters
        # have no symbol)
        v = long_at(addr - 2)
        if v % 2 == 0 and 0x100 <= v < len(codebytes):
            near = [long_at(q) for q in range(addr - 96, addr + 96, 2) if q != addr - 2]
            if (v in func_starts and sum(1 for w in near if w in func_starts) >= 2) or near.count(v) >= 2:
                return True
        # the word belongs to a run of at least 4 longs that are all even
        # addresses inside the code hunk (a table of code pointers)
        for p in (addr - 2, addr):
            run = 0
            for q in range(p - 12, p + 13, 4):
                if 0 <= q and q + 4 <= len(codebytes):
                    v = int.from_bytes(codebytes[q:q + 4], "big")
                    run = run + 1 if (v % 2 == 0 and 0x100 <= v < len(codebytes)) else 0
                    if run >= 4 and q - 12 <= p <= q:
                        return True
                else:
                    run = 0
        return False

    def in_data_island(i, start):
        # a forbidden decode is data if it is inside a table of code
        # addresses, or if, going back from it, we meet a data word or an
        # unconditional control transfer before 8 plausible instructions
        # (i.e. the bytes cannot be reached sequentially)
        if in_address_table(addrs[i]):
            return True
        for k in range(1, 9):
            j = i - k
            if j < 0 or addrs[j] < start:
                return False
            mnem, _ = code[addrs[j]]
            if mnem == ".data" or FORBIDDEN.match(mnem):
                return True
            if FLOW_END.match(mnem):
                return True
        return False

    findings = {}
    islands = {}
    checked = 0
    for start, end, name in functions:
        i = bisect.bisect_left(addrs, start)
        while i < len(addrs) and addrs[i] < end:
            mnem, text = code[addrs[i]]
            if mnem != ".data":
                checked += 1
            if FORBIDDEN.match(mnem):
                target = islands if in_data_island(i, start) else findings
                target.setdefault(name, []).append(text)
            i += 1

    demangle = lambda n: pretty.get(n, n)
    errors = 0
    print("functions: %d, instructions checked: %d" % (len(functions), checked))
    for name, lines in sorted(islands.items()):
        print("DATA     %s: %d word(s) in a data island (jump/constant table), not executable: %s"
              % (demangle(name), len(lines), lines[0]))
    for name, lines in sorted(findings.items()):
        plain = name.lstrip("_")
        if plain in ALLOWED or name in ALLOWED:
            print("ALLOWED  %s (%d): %s" % (plain, len(lines), ALLOWED.get(plain, ALLOWED.get(name))))
            continue
        errors += 1
        print("FORBIDDEN in %s:" % demangle(name))
        for l in lines[:6]:
            print("    " + l)
    print("RESULT: %s" % ("clean (68020 without FPU/MMU)" if errors == 0 else "%d functions with forbidden instructions" % errors))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
