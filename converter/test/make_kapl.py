#!/usr/bin/env python3
"""Builds a synthetic Double Fine "KAPL" container (format of ScummPAKFile::readIndex
in engines/scumm/file_engine.cpp) to test the converter.
Usage: make_kapl.py <out> <ft:0|1> <name-in-pak>=<file on disk> ...
"""
import struct, sys

out, ft = sys.argv[1], sys.argv[2] == '1'
items = [a.split('=', 1) for a in sys.argv[3:]]
datas = [open(f, 'rb').read() for _, f in items]
rec = 24 if ft else 20
entries_off = 32
names = b''.join(n.encode() + b'\0' for n, _ in items)
names_off = entries_off + rec * len(items)
data_off = (names_off + len(names) + 15) // 16 * 16
entries = b''
pos = 0
name_pos = 0
for (n, _), d in zip(items, datas):
    if ft:
        entries += struct.pack('<QIIQ', pos, name_pos, len(d), 0)
    else:
        entries += struct.pack('<IIIII', pos, name_pos, len(d), 0, 0)
    pos += len(d)
    name_pos += len(n) + 1
if ft:
    hdr = b'KAPL' + struct.pack('<IIIIIII', 1, entries_off, 32, names_off, data_off, data_off - 32, len(entries))
else:
    hdr = b'KAPL' + struct.pack('<IIIIIII', 1, 32, entries_off, names_off, data_off, data_off - 32, len(entries))
with open(out, 'wb') as f:
    f.write(hdr + entries + names)
    f.write(b'\0' * (data_off - 32 - len(entries) - len(names)))
    for d in datas:
        f.write(d)
