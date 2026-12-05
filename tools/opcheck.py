#!/usr/bin/env python3
"""Will this AmigaOS m68k exe run on a bare 68020/68EC020?  Flags FPU (F-line),
MMU (pmove, pflush, ptest...), 040/060 only (move16, cinv, cpush) and movec.

Wants the unstripped exe.  Only function symbols get looked at, the tables
and vtables in the code hunk would disassemble to junk otherwise.

usage: python3 -I opcheck.py scummvm [--objdump m68k-amigaos-objdump] [--nm m68k-amigaos-nm]
(also --objcopy; c++filt has to be in PATH)
exit 0 when clean, allowed exceptions are printed with the reason
"""
import argparse
import re
import subprocess
import sys

FORBIDDEN = re.compile(r"^(f[a-z]+|move16|cinv[a-z]*|cpush[a-z]*|pflush[a-z]*|pmove[a-z]*|ptest[a-z]*|pload[a-z]*|movec|plpa[a-z]*)$")

# there, but never run without an FPU (libnix checks AttnFlags first)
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

    # raw .text, hunk at 0 like the disassembly, to spot tables of code
    # addresses (computed goto tables)
    import os
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        raw = os.path.join(tmp, "text.bin")
        subprocess.run([args.objcopy, "-O", "binary", "--only-section=.text", args.exe, raw], check=True)
        with open(raw, "rb") as f:
            codebytes = f.read()

    # symbols by address, a function runs up to the next one
    nm = subprocess.run([args.nm, "--defined-only", "--numeric-sort", args.exe],
                        capture_output=True, text=True, check=True).stdout
    syms = []
    for line in nm.splitlines():
        parts = line.split(" ", 2)
        if len(parts) == 3:
            syms.append((int(parts[0], 16), parts[1], parts[2]))
    dis = subprocess.run([args.objdump, "-d", "-m", "m68k:68020", "--no-show-raw-insn", args.exe],
                         capture_output=True, text=True, check=True).stdout

    # rodata (vtables, tables) sits in the code hunk with T symbols too.
    # Taken as functions: C++ names that demangle to a signature, C names
    # that some jsr/bsr/jmp goes to.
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

    # keep objdump's .short/.byte/.long lines too, they mark data islands
    # (switch and constant tables gcc puts inside functions) that a linear
    # sweep decodes as garbage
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

    # longs the loader relocates: addresses, never opcodes.  One that ends
    # in f2xx (a pointer to something at xxf2xx) reads as an FPU opcode
    relocs = set()
    section = None
    for line in subprocess.run([args.objdump, "-r", args.exe], capture_output=True, text=True, check=True).stdout.splitlines():
        if line.startswith("RELOCATION RECORDS FOR"):
            section = line.split("[")[-1].rstrip("]:")
        elif section == ".text":
            parts = line.split()
            if len(parts) >= 2 and parts[1] == "RELOC32":
                relocs.add(int(parts[0], 16))

    def in_address_table(addr):
        if addr - 2 in relocs:
            return True
        # long at addr-2 points into the code and is a function start with
        # 2+ more function starts within 96 bytes, or shows up 2+ more times
        # there.  Struct tables with function pointers, e.g.
        # Graphics::getFastBlitFunc() (static blitters, no symbols)
        v = long_at(addr - 2)
        if v % 2 == 0 and 0x100 <= v < len(codebytes):
            near = [long_at(q) for q in range(addr - 96, addr + 96, 2) if q != addr - 2]
            if (v in func_starts and sum(1 for w in near if w in func_starts) >= 2) or near.count(v) >= 2:
                return True
        # or part of a run of 4+ longs that are all even code addresses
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
        # data if it's in a code address table, or if one of the 8 lines
        # before it (same function) is data, another forbidden opcode or
        # rts/jmp/bra and friends, i.e. not reachable by falling through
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
