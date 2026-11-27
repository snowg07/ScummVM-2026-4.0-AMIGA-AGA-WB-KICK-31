#!/usr/bin/env python3
"""Adds synthetic subtitles (TRES chunks) to a SMUSH movie, to test the
deferred subtitle drawing of the AGA SMUSH player.

Usage: make_tres_san.py <in.san> <out.san> <out.trs>
Each frame gets a TRES chunk after its FOBJ: string 1 (centred) on frames
0-29, 60-89, ..., string 2 (centred, word wrap in a box) on the others.
"""
import struct, sys

src, dst, trs = sys.argv[1:4]
data = open(src, 'rb').read()
assert data[:4] == b'ANIM', 'not an uncompressed SMUSH movie'

def tres(frame):
	sid = 1 + (frame // 30) % 2
	if sid == 1:
		body = struct.pack('<8h', 160, 150, 0x01, 0, 0, 320, 200, 0)
	else:
		body = struct.pack('<8h', 160, 20, 0x05, 40, 20, 240, 120, 0)
	body += struct.pack('<H', sid)
	return b'TRES' + struct.pack('>I', len(body)) + body

out = bytearray(b'ANIM\0\0\0\0')
pos, frame = 8, 0
while pos + 8 <= len(data):
	tag, size = data[pos:pos + 4], struct.unpack('>I', data[pos + 4:pos + 8])[0]
	chunk = data[pos + 8:pos + 8 + size]
	pos += 8 + size + (size & 1)
	if tag != b'FRME':
		out += tag + struct.pack('>I', size) + chunk + (b'\0' if size & 1 else b'')
		continue
	# Rebuild the frame: subchunks, then TRES after the FOBJ
	sub, p = bytearray(), 0
	while p + 8 <= len(chunk):
		st, ss = chunk[p:p + 4], struct.unpack('>I', chunk[p + 4:p + 8])[0]
		sub += chunk[p:p + 8 + ss] + (b'\0' if ss & 1 else b'')
		p += 8 + ss + (ss & 1)
		if st == b'FOBJ':
			sub += tres(frame)
	out += b'FRME' + struct.pack('>I', len(sub)) + sub
	frame += 1
struct.pack_into('>I', out, 4, len(out) - 8)
open(dst, 'wb').write(out)
open(trs, 'wb').write(b'#1\r\nSOTTOTITOLO DI PROVA 1\r\n\r\n'
					  b'#2\r\nSECONDO SOTTOTITOLO, CON A CAPO AUTOMATICO DENTRO UN RIQUADRO\r\n\r\n')
print('%d frames' % frame)
