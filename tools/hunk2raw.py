#!/usr/bin/env python3
"""hunk2raw.py - flatten an AmigaOS hunk executable into a relocated raw image.

Pure standard library.  Run with ``python3 -I hunk2raw.py ...``.

What it does
  * parses HUNK_HEADER (0x3F3) incl. the resident-library list, the hunk
    size table and its memory-flag bits (bit 30 = CHIP, bit 31 = FAST,
    both set = an extra long with the full MEMF_ attribute mask follows);
  * reads CODE (0x3E9), DATA (0x3EA), BSS (0x3EB) hunks, plus NAME (0x3E8),
    UNIT (0x3E7), SYMBOL (0x3F0), DEBUG (0x3F1) and END (0x3F2);
  * applies RELOC32 (0x3EC), RELOC32SHORT (0x3FC) and 0x3F7 (HUNK_DREL32,
    which dos.library LoadSeg() treats as RELOC32SHORT in load files);
    HUNK_RELRELOC32 (0x3FD) is applied as a PC-relative 32-bit fixup;
  * lays the hunks out contiguously (8-byte aligned) from --base (default
    0x00200000), zero-fills BSS and the uninitialised tail of CODE/DATA;
  * writes the flat image (entry = start of hunk 0) and a JSON map.

Usage
  python3 -I hunk2raw.py <exe> -o out.bin --map out.map.json [--base 0x200000]
  python3 -I hunk2raw.py <exe> --summary        # hunk table only, no output

Exit status is non-zero on parse errors or when a relocated pointer falls
outside the image (validation failure).
"""

import argparse
import json
import struct
import sys

HUNK_UNIT = 0x3E7
HUNK_NAME = 0x3E8
HUNK_CODE = 0x3E9
HUNK_DATA = 0x3EA
HUNK_BSS = 0x3EB
HUNK_RELOC32 = 0x3EC
HUNK_RELOC16 = 0x3ED
HUNK_RELOC8 = 0x3EE
HUNK_EXT = 0x3EF
HUNK_SYMBOL = 0x3F0
HUNK_DEBUG = 0x3F1
HUNK_END = 0x3F2
HUNK_HEADER = 0x3F3
HUNK_OVERLAY = 0x3F5
HUNK_BREAK = 0x3F6
HUNK_DREL32 = 0x3F7
HUNK_DREL16 = 0x3F8
HUNK_DREL8 = 0x3F9
HUNK_LIB = 0x3FA
HUNK_INDEX = 0x3FB
HUNK_RELOC32SHORT = 0x3FC
HUNK_RELRELOC32 = 0x3FD
HUNK_ABSRELOC16 = 0x3FE

TYPE_NAMES = {HUNK_CODE: "CODE", HUNK_DATA: "DATA", HUNK_BSS: "BSS"}

MEMF_PUBLIC = 1 << 0
MEMF_CHIP = 1 << 1
MEMF_FAST = 1 << 2

ALIGN = 8


class HunkError(Exception):
    pass


class Reader:
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def eof(self):
        return self.pos >= len(self.data)

    def u32(self):
        if self.pos + 4 > len(self.data):
            raise HunkError("unexpected end of file at 0x%x" % self.pos)
        v = struct.unpack_from(">I", self.data, self.pos)[0]
        self.pos += 4
        return v

    def u16(self):
        if self.pos + 2 > len(self.data):
            raise HunkError("unexpected end of file at 0x%x" % self.pos)
        v = struct.unpack_from(">H", self.data, self.pos)[0]
        self.pos += 2
        return v

    def raw(self, n):
        if self.pos + n > len(self.data):
            raise HunkError("unexpected end of file at 0x%x (+%d)" % (self.pos, n))
        b = self.data[self.pos:self.pos + n]
        self.pos += n
        return b

    def align4(self):
        self.pos = (self.pos + 3) & ~3

    def string_longs(self, nlongs):
        return self.raw(nlongs * 4).rstrip(b"\0").decode("latin-1")


def memflags_from_bits(top2, ext=None):
    """Return (label, MEMF mask) for the two high bits of a size/type long."""
    if top2 == 0:
        return "ANY", MEMF_PUBLIC
    if top2 == 1:
        return "CHIP", MEMF_CHIP | MEMF_PUBLIC
    if top2 == 2:
        return "FAST", MEMF_FAST | MEMF_PUBLIC
    # both bits: extended attribute long
    mask = ext if ext is not None else 0
    if mask & MEMF_CHIP:
        label = "CHIP"
    elif mask & MEMF_FAST:
        label = "FAST"
    else:
        label = "ANY"
    return label + "(ext=0x%08x)" % mask, mask


def parse(data):
    r = Reader(data)
    if r.u32() != HUNK_HEADER:
        raise HunkError("not a load file: missing HUNK_HEADER (0x3F3)")
    libs = []
    while True:
        n = r.u32()
        if n == 0:
            break
        libs.append(r.string_longs(n))
    table_size = r.u32()
    first = r.u32()
    last = r.u32()
    nhunks = last - first + 1
    if nhunks <= 0 or nhunks > 65536:
        raise HunkError("bad hunk range first=%d last=%d" % (first, last))
    hunks = []
    for i in range(nhunks):
        raw_size = r.u32()
        top2 = raw_size >> 30
        ext = r.u32() if top2 == 3 else None
        label, mask = memflags_from_bits(top2, ext)
        hunks.append({
            "index": i,
            "type": None,
            "name": None,
            "mem_size": (raw_size & 0x3FFFFFFF) * 4,
            "file_size": 0,
            "memflags": label,
            "memf_mask": mask,
            "header_flags_raw": top2,
            "data": b"",
            "relocs": [],      # (kind, target, [offsets])
            "symbols": [],     # (name, offset)
            "debug": [],       # sizes in bytes
        })

    cur = -1
    pending_name = None
    while not r.eof():
        if len(data) - r.pos < 4:
            break  # trailing padding
        word = r.u32()
        htype = word & 0x1FFFFFFF  # strip HUNKF_ADVISORY/CHIP/FAST
        hflags = word >> 30
        if htype in (HUNK_CODE, HUNK_DATA, HUNK_BSS):
            cur += 1
            if cur >= nhunks:
                raise HunkError("more hunks than announced in header")
            h = hunks[cur]
            h["type"] = TYPE_NAMES[htype]
            if pending_name:
                h["name"] = pending_name
                pending_name = None
            if hflags and h["header_flags_raw"] == 0:
                label, mask = memflags_from_bits(hflags)
                h["memflags"] = label + "(hunk)"
                h["memf_mask"] = mask
            n = (r.u32() & 0x3FFFFFFF) * 4
            if htype == HUNK_BSS:
                h["file_size"] = 0
                h["mem_size"] = max(h["mem_size"], n)
            else:
                h["file_size"] = n
                h["data"] = r.raw(n)
                if n > h["mem_size"]:
                    h["mem_size"] = n
        elif htype in (HUNK_RELOC32, HUNK_RELOC32SHORT, HUNK_DREL32,
                       HUNK_RELRELOC32):
            if cur < 0:
                raise HunkError("relocation before first hunk")
            short = htype != HUNK_RELOC32
            kind = "rel" if htype == HUNK_RELRELOC32 else "abs"
            rd = r.u16 if short else r.u32
            while True:
                n = rd()
                if n == 0:
                    break
                target = rd()
                offs = [rd() for _ in range(n)]
                hunks[cur]["relocs"].append((kind, target, offs))
            if short:
                r.align4()
        elif htype in (HUNK_RELOC16, HUNK_RELOC8, HUNK_DREL16, HUNK_DREL8,
                       HUNK_ABSRELOC16):
            raise HunkError("unsupported relocation type 0x%x at 0x%x"
                            % (htype, r.pos - 4))
        elif htype == HUNK_SYMBOL:
            while True:
                n = r.u32() & 0x00FFFFFF
                if n == 0:
                    break
                name = r.string_longs(n)
                val = r.u32()
                hunks[max(cur, 0)]["symbols"].append((name, val))
        elif htype == HUNK_DEBUG:
            n = r.u32()
            r.raw(n * 4)
            hunks[max(cur, 0)]["debug"].append(n * 4)
        elif htype == HUNK_NAME:
            pending_name = r.string_longs(r.u32())
        elif htype == HUNK_UNIT:
            r.string_longs(r.u32())
        elif htype == HUNK_END:
            pass
        elif htype == HUNK_BREAK:
            break
        elif htype == HUNK_OVERLAY:
            raise HunkError("overlay executables are not supported")
        elif htype == 0 and all(b == 0 for b in data[r.pos:]):
            break  # zero padding at end of file
        else:
            raise HunkError("unknown hunk type 0x%x at file offset 0x%x"
                            % (word, r.pos - 4))
    if cur != nhunks - 1:
        raise HunkError("header announced %d hunks, found %d" % (nhunks, cur + 1))
    return {"libs": libs, "table_size": table_size, "first": first,
            "last": last, "hunks": hunks}


def layout(info, base):
    addr = base
    for h in info["hunks"]:
        addr = (addr + ALIGN - 1) & ~(ALIGN - 1)
        h["load_address"] = addr
        addr += h["mem_size"]
    return addr - base


def build_image(info, base):
    total = layout(info, base)
    img = bytearray(total)
    for h in info["hunks"]:
        off = h["load_address"] - base
        img[off:off + len(h["data"])] = h["data"]
    hunks = info["hunks"]
    bad = []
    count = 0
    for h in hunks:
        hb = h["load_address"]
        for kind, target, offs in h["relocs"]:
            if target >= len(hunks):
                raise HunkError("reloc in hunk %d targets missing hunk %d"
                                % (h["index"], target))
            tbase = hunks[target]["load_address"]
            delta = tbase - hb if kind == "rel" else tbase
            for o in offs:
                if o + 4 > h["mem_size"]:
                    raise HunkError("reloc offset 0x%x outside hunk %d"
                                    % (o, h["index"]))
                p = hb - base + o
                v = struct.unpack_from(">I", img, p)[0]
                nv = (v + delta) & 0xFFFFFFFF
                struct.pack_into(">I", img, p, nv)
                count += 1
                if kind == "abs":
                    t = hunks[target]
                    lo = t["load_address"]
                    hi = lo + t["mem_size"]
                    # a pointer one past the end of a hunk is legal (end symbols)
                    if not (lo <= nv <= hi):
                        bad.append({"site": hb + o, "hunk": h["index"],
                                    "target": target, "value": nv})
    return img, count, bad


def hexa(v):
    return "0x%08x" % v


def print_summary(info, base, out=sys.stdout):
    layout(info, base)
    tot = {"CODE": 0, "DATA": 0, "BSS": 0}
    print("hunks: %d (first=%d last=%d)%s" % (
        len(info["hunks"]), info["first"], info["last"],
        "  resident libs: %s" % info["libs"] if info["libs"] else ""), file=out)
    print("%-3s %-4s %10s %10s %-16s %-10s %7s %5s %s" % (
        "#", "type", "file", "mem", "memflags", "load", "relocs", "syms",
        "debug"), file=out)
    chip = []
    for h in info["hunks"]:
        nrel = sum(len(o) for _, _, o in h["relocs"])
        tot[h["type"]] += h["mem_size"]
        if h["memf_mask"] & MEMF_CHIP:
            chip.append(h)
        print("%-3d %-4s %10d %10d %-16s %-10s %7d %5d %s" % (
            h["index"], h["type"], h["file_size"], h["mem_size"],
            h["memflags"], hexa(h["load_address"]), nrel, len(h["symbols"]),
            sum(h["debug"]) or "-"), file=out)
    print("total: code=%d data=%d bss=%d (all=%d bytes)" % (
        tot["CODE"], tot["DATA"], tot["BSS"], sum(tot.values())), file=out)
    if chip:
        print("CHIP-flagged hunks: %s (%d bytes)" % (
            ", ".join("#%d %s %d" % (h["index"], h["type"], h["mem_size"])
                      for h in chip), sum(h["mem_size"] for h in chip)), file=out)
    else:
        print("CHIP-flagged hunks: none", file=out)
    return tot, chip


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("exe")
    ap.add_argument("-o", "--output", help="flat image (.bin)")
    ap.add_argument("--map", help="JSON map output")
    ap.add_argument("--base", default="0x00200000",
                    help="load address of hunk 0 (default 0x00200000)")
    ap.add_argument("--summary", action="store_true",
                    help="print hunk table and size totals only")
    a = ap.parse_args(argv)
    base = int(a.base, 0)
    if base & (ALIGN - 1):
        ap.error("--base must be %d-byte aligned" % ALIGN)
    with open(a.exe, "rb") as f:
        data = f.read()
    try:
        info = parse(data)
    except HunkError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    if a.summary:
        print_summary(info, base)
        return 0
    if not a.output and not a.map:
        ap.error("need -o and/or --map (or --summary)")
    try:
        img, nrel, bad = build_image(info, base)
    except HunkError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    if a.output:
        with open(a.output, "wb") as f:
            f.write(img)
    syms = []
    for h in info["hunks"]:
        for name, val in h["symbols"]:
            syms.append({"name": name, "hunk": h["index"],
                         "offset": hexa(val),
                         "address": hexa(h["load_address"] + val)})
    m = {
        "source": a.exe,
        "base": hexa(base),
        "entry": hexa(info["hunks"][0]["load_address"]),
        "image_size": len(img),
        "alignment": ALIGN,
        "resident_libs": info["libs"],
        "hunks": [{
            "index": h["index"],
            "type": h["type"],
            "name": h["name"],
            "file_size": h["file_size"],
            "mem_size": h["mem_size"],
            "memflags": h["memflags"],
            "memf_mask": hexa(h["memf_mask"]),
            "load_address": hexa(h["load_address"]),
            "end_address": hexa(h["load_address"] + h["mem_size"]),
            "relocs": {str(t): sum(len(o) for k, tt, o in h["relocs"] if tt == t)
                       for t in sorted({tt for _, tt, _ in h["relocs"]})},
            "debug_bytes": sum(h["debug"]),
        } for h in info["hunks"]],
        "symbols": syms,
        "validation": {"relocations_applied": nrel,
                       "out_of_range": len(bad),
                       "out_of_range_samples": [
                           {k: (hexa(v) if k in ("site", "value") else v)
                            for k, v in b.items()} for b in bad[:20]]},
    }
    if a.map:
        with open(a.map, "w") as f:
            json.dump(m, f, indent=1)
    print_summary(info, base, out=sys.stderr)
    print("image: %d bytes at %s, entry %s, %d relocations applied, "
          "%d out of range" % (len(img), hexa(base), m["entry"], nrel,
                               len(bad)), file=sys.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
