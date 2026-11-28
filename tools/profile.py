#!/usr/bin/env python3
"""PC samples of PROGDIR:profile.bin (amigaaga backend, --debuglevel=4 or up)
-> functions of the unstripped exe.  profile.bin: 'PROF', run time address
of main, then big endian PCs.  Hits in ROM/libraries count as [outside],
--rom and --lvo put names on them.

usage: python3 -I profile.py profile.bin scummvm [--nm m68k-amigaos-nm] [--top 40]
"""
import argparse
import bisect
import collections
import struct
import subprocess
import sys


def load_symbols(nm, exe):
    out = subprocess.run([nm, "-C", "--defined-only", "--numeric-sort", exe],
                         capture_output=True, text=True, check=True).stdout
    addrs, names, main = [], [], None
    for line in out.splitlines():
        parts = line.split(" ", 2)
        if len(parts) < 3 or parts[1] not in "TtWw":
            continue
        addr = int(parts[0], 16)
        addrs.append(addr)
        names.append(parts[2])
        if parts[2] == "main":
            main = addr
    return addrs, names, main


# exec.library LVOs (NDK 3.2)
EXEC_LVO = {30: "Supervisor", 72: "InitCode", 78: "InitStruct", 84: "MakeLibrary", 120: "Disable", 126: "Enable",
    132: "Forbid", 138: "Permit", 144: "SetSR", 150: "SuperState", 156: "UserState", 162: "SetIntVector",
    168: "AddIntServer", 174: "RemIntServer", 180: "Cause", 186: "Allocate", 192: "Deallocate",
    198: "AllocMem", 204: "AllocAbs", 210: "FreeMem", 216: "AvailMem", 222: "AllocEntry", 228: "FreeEntry",
    234: "Insert", 240: "AddHead", 246: "AddTail", 252: "Remove", 258: "RemHead", 264: "RemTail",
    270: "Enqueue", 276: "FindName", 282: "AddTask", 288: "RemTask", 294: "FindTask", 300: "SetTaskPri",
    306: "SetSignal", 312: "SetExcept", 318: "Wait", 324: "Signal", 330: "AllocSignal", 336: "FreeSignal",
    342: "AllocTrap", 348: "FreeTrap", 354: "AddPort", 360: "RemPort", 366: "PutMsg", 372: "GetMsg",
    378: "ReplyMsg", 384: "WaitPort", 390: "FindPort", 396: "AddLibrary", 402: "RemLibrary",
    408: "OldOpenLibrary", 414: "CloseLibrary", 420: "SetFunction", 426: "SumLibrary", 432: "AddDevice",
    438: "RemDevice", 444: "OpenDevice", 450: "CloseDevice", 456: "DoIO", 462: "SendIO", 468: "CheckIO",
    474: "WaitIO", 480: "AbortIO", 486: "AddResource", 492: "RemResource", 498: "OpenResource",
    552: "OpenLibrary", 558: "InitSemaphore", 564: "ObtainSemaphore", 570: "ReleaseSemaphore",
    576: "AttemptSemaphore", 582: "ObtainSemaphoreList", 588: "ReleaseSemaphoreList", 594: "FindSemaphore",
    600: "AddSemaphore", 606: "RemSemaphore", 612: "SumKickData", 618: "AddMemList", 624: "CopyMem",
    630: "CopyMemQuick", 636: "CacheClearU", 642: "CacheClearE", 648: "CacheControl", 654: "CreateIORequest",
    660: "DeleteIORequest", 666: "CreateMsgPort", 672: "DeleteMsgPort", 678: "ObtainSemaphoreShared",
    684: "AllocVec", 690: "FreeVec", 696: "CreatePool", 702: "DeletePool", 708: "AllocPooled",
    714: "FreePooled", 720: "AttemptSemaphoreShared", 726: "ColdReboot", 732: "StackSwap"}


def rom_modules(rom, base):
    """RomTags (0x4AFC, matchtag pointing back) of a Kickstart image -> (start, endskip, name)."""
    mods = []
    for off in range(0, len(rom) - 26, 2):
        if rom[off:off + 2] != b"\x4a\xfc":
            continue
        match, endskip = struct.unpack(">II", rom[off + 2:off + 10])
        if match != base + off:
            continue
        name_ptr = struct.unpack(">I", rom[off + 14:off + 18])[0] - base
        name = b""
        if 0 <= name_ptr < len(rom):
            name = rom[name_ptr:rom.index(b"\0", name_ptr)][:40]
        mods.append((base + off, endskip, name.decode("latin-1").strip()))
    return mods


def rom_name(ranges, pc):
    best = None
    for start, end, name in ranges:
        if start <= pc:
            best = (start, end, name)
        else:
            break
    if best and pc < max(best[1], best[0] + 1):
        return "%s" % best[2]
    if best:
        return "after %s (%06x)" % (best[2], pc & 0xFFFF00)
    return "%06x" % (pc & 0xFFF000)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("profile")
    ap.add_argument("exe")
    ap.add_argument("--nm", default="m68k-amigaos-nm")
    ap.add_argument("--top", type=int, default=40)
    ap.add_argument("--range", help="sample index range FIRST:LAST (see the s<N> markers in scummvm.log)")
    ap.add_argument("--lvo", help="scummvm.log with 'LVO exec -N ADDR' lines: names exec.library functions")
    ap.add_argument("--rom", action="append", default=[],
                    help="Kickstart image(s) to name ROM modules, as FILE@HEXBASE (e.g. kick.rom@f80000)")
    args = ap.parse_args()

    data = open(args.profile, "rb").read()
    magic, main_rt = struct.unpack(">II", data[:8])
    if magic != 0x50524F46:
        sys.exit("not a profile file")
    samples = struct.unpack(">%dI" % ((len(data) - 8) // 4), data[8:8 + (len(data) - 8) // 4 * 4])

    if args.range:
        first, last = (int(x) for x in args.range.split(":"))
        samples = samples[first:last]

    rom_ranges = []
    for spec in args.rom:
        path, base_s = spec.rsplit("@", 1)
        rom_ranges += rom_modules(open(path, "rb").read(), int(base_s, 16))
    rom_ranges.sort()

    lvo_addrs = []
    if args.lvo:
        import re
        for line in open(args.lvo, errors="replace"):
            m = re.search(r"LVO exec -(\d+) ([0-9a-fA-F]{8})", line)
            if m:
                lvo_addrs.append((int(m.group(2), 16), EXEC_LVO.get(int(m.group(1)), "LVO -" + m.group(1))))
        lvo_addrs.sort()

    addrs, names, main_nm = load_symbols(args.nm, args.exe)
    if main_nm is None:
        sys.exit("main not found in the symbol table")
    base = main_rt - main_nm
    text_end = addrs[-1] + 0x10000

    hist = collections.Counter()
    outside = 0
    for pc in samples:
        off = pc - base
        if off < 0 or off > text_end:
            outside += 1
            name = rom_name(rom_ranges, pc)
            if lvo_addrs and name == "exec.library":
                j = bisect.bisect_right([a for a, _ in lvo_addrs], pc) - 1
                if j >= 0 and pc - lvo_addrs[j][0] < 0x400:
                    name = "exec." + lvo_addrs[j][1]
            hist["[outside] " + name] += 1
            continue
        i = bisect.bisect_right(addrs, off) - 1
        hist[names[i] if i >= 0 else "?"] += 1

    total = len(samples)
    print("samples: %d (outside the executable, i.e. ROM/libraries: %d = %.1f%%)"
          % (total, outside, 100.0 * outside / max(total, 1)))
    for name, n in hist.most_common(args.top):
        print("%6d %5.1f%%  %s" % (n, 100.0 * n / total, name[:150]))


if __name__ == "__main__":
    main()
