/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */


#include "backends/graphics/amigaaga/amigaaga-c2p.h"

namespace AmigaAGA {

/*
 * 32 pixels = 8 big endian longs of 4 pixels, transposed into 8 longs (one
 * per plane) by 5 merge passes. As a bit matrix, row = long index (i2 i1 i0),
 * column = (q1 q0 b2 b1 b0) with pixel = 4*i + q, b = 7 - bit. Each pass
 * swaps one row bit with one column bit:
 *   1: row 2 <-> col 4   shift 16   0x0000ffff
 *   2: row 1 <-> col 3   shift  8   0x00ff00ff
 *   3: row 0 <-> col 2   shift  4   0x0f0f0f0f
 *   4: row 2 <-> col 1   shift  2   0x33333333
 *   5: row 1 <-> col 0   shift  1   0x55555555
 * Then column = pixel, and rows 0..7 hold planes 7, 3, 6, 2, 5, 1, 4, 0.
 * Same network as the classic PD c2p routines (Kalms). The 020 asm version
 * has to give identical output.
 */

#define C2P_MERGE(hi, lo, mask, shift) \
	do { \
		uint32 t_ = (((hi) >> (shift)) ^ (lo)) & (mask); \
		(lo) ^= t_; \
		(hi) ^= t_ << (shift); \
	} while (0)

/*
 * Passes that don't share a bit commute, so both row bit 2 passes (shift 16,
 * then 2) go first. That leaves two independent groups of 4 longs (rows 0-3,
 * 4-7), 5 registers each, small enough for GCC to keep in data registers.
 * Same result as the order above.
 */
static inline void c2pGroup(uint32 a0, uint32 a1, uint32 a2, uint32 a3, byte *const *dst, int offset) {
	// pass 2: rows (x, x + 2), shift 8
	C2P_MERGE(a2, a0, 0x00ff00ff, 8);
	C2P_MERGE(a3, a1, 0x00ff00ff, 8);
	// pass 3: rows (x, x + 1), shift 4
	C2P_MERGE(a1, a0, 0x0f0f0f0f, 4);
	C2P_MERGE(a3, a2, 0x0f0f0f0f, 4);
	// pass 5: rows (x, x + 2), shift 1
	C2P_MERGE(a2, a0, 0x55555555, 1);
	C2P_MERGE(a3, a1, 0x55555555, 1);

	*(uint32 *)(dst[0] + offset) = a0;
	*(uint32 *)(dst[1] + offset) = a1;
	*(uint32 *)(dst[2] + offset) = a2;
	*(uint32 *)(dst[3] + offset) = a3;
}

static inline void c2p32(const byte *src, byte *const *groupA, byte *const *groupB, int offset) {
	const uint32 *s = (const uint32 *)src;
	uint32 a0 = s[0], a1 = s[1], a2 = s[2], a3 = s[3];
	uint32 a4 = s[4], a5 = s[5], a6 = s[6], a7 = s[7];

	// passes 1 and 4: rows (x, x + 4), shifts 16 and 2
	C2P_MERGE(a4, a0, 0x0000ffff, 16);
	C2P_MERGE(a4, a0, 0x33333333, 2);
	C2P_MERGE(a5, a1, 0x0000ffff, 16);
	C2P_MERGE(a5, a1, 0x33333333, 2);
	C2P_MERGE(a6, a2, 0x0000ffff, 16);
	C2P_MERGE(a6, a2, 0x33333333, 2);
	C2P_MERGE(a7, a3, 0x0000ffff, 16);
	C2P_MERGE(a7, a3, 0x33333333, 2);

	// A = planes 7,3,6,2   B = planes 5,1,4,0
	c2pGroup(a0, a1, a2, a3, groupA, offset);
	c2pGroup(a4, a5, a6, a7, groupB, offset);
}

#undef C2P_MERGE

#if defined(__amigaos3__)
extern "C" void amigaC2P020(const byte *src, byte *plane0, uint32 delta, int groupsPerRow, int rows,
							int srcModulo, int dstModulo);
#endif

void c2pRect(const byte *chunky, int chunkyPitch, byte *const planes[8], int bytesPerRow,
			 int x, int y, int w, int h) {
	c2pBlock(chunky + y * chunkyPitch + x, chunkyPitch, planes, bytesPerRow, x, y, w, h);
}

void c2pBlock(const byte *chunky, int chunkyPitch, byte *const planes[8], int bytesPerRow,
			  int x, int y, int w, int h) {
	const int groups = w >> 5;
	if (groups <= 0 || h <= 0)
		return;
	// rebase to pixel (0, 0), the rest works in plane coordinates
	chunky -= y * chunkyPitch + x;

#if defined(__amigaos3__)
	// asm needs equally spaced planes, always true for Intuition screen
	// bitmaps, interleaved or not
	const uint32 delta = (uint32)(planes[1] - planes[0]);
	bool equallySpaced = true;
	for (int p = 2; p < 8; ++p)
		equallySpaced &= (uint32)(planes[p] - planes[0]) == p * delta;
	if (equallySpaced) {
		amigaC2P020(chunky + y * chunkyPitch + x, planes[0] + y * bytesPerRow + (x >> 3), delta,
					groups, h, chunkyPitch - w, bytesPerRow - (w >> 3));
		return;
	}
#endif

	const byte *srcRow = chunky + y * chunkyPitch + x;
	int planeOffset = y * bytesPerRow + (x >> 3);

	byte *const groupA[4] = { planes[7], planes[3], planes[6], planes[2] };
	byte *const groupB[4] = { planes[5], planes[1], planes[4], planes[0] };
	for (int row = 0; row < h; ++row) {
		const byte *src = srcRow;
		int offset = planeOffset;
		for (int g = 0; g < groups; ++g) {
			c2p32(src, groupA, groupB, offset);
			src += 32;
			offset += 4;
		}
		srcRow += chunkyPitch;
		planeOffset += bytesPerRow;
	}
}

} // End of namespace AmigaAGA
