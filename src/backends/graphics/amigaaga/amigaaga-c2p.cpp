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
 * 32 pixels (8 longs of 4 chunky pixels, big endian) are transposed into
 * 8 longs, one per bitplane, with 5 passes of "delta swaps" (merges).
 *
 * Seen as a bit matrix, the row index of a long is (i2 i1 i0) and the column
 * index of a bit is (q1 q0 b2 b1 b0), where pixel = 4*i + q and b = 7 - bit.
 * Each pass exchanges one row bit with one column bit:
 *   pass 1: row bit 2 <-> column bit 4 (shift 16, mask 0x0000ffff)
 *   pass 2: row bit 1 <-> column bit 3 (shift  8, mask 0x00ff00ff)
 *   pass 3: row bit 0 <-> column bit 2 (shift  4, mask 0x0f0f0f0f)
 *   pass 4: row bit 2 <-> column bit 1 (shift  2, mask 0x33333333)
 *   pass 5: row bit 1 <-> column bit 0 (shift  1, mask 0x55555555)
 * leaving the column index equal to the pixel index and each row holding
 * one bitplane (rows 0..7 -> planes 7, 3, 6, 2, 5, 1, 4, 0).
 *
 * This is the same merge network used by the classic public domain c2p
 * routines (Kalms); the 68020 assembly version must produce identical output.
 */

#define C2P_MERGE(hi, lo, mask, shift) \
	do { \
		uint32 t_ = (((hi) >> (shift)) ^ (lo)) & (mask); \
		(lo) ^= t_; \
		(hi) ^= t_ << (shift); \
	} while (0)

/*
 * The five passes swap disjoint (row bit, column bit) pairs, so the ones
 * that do not share a bit commute: doing the two passes on row bit 2 first
 * (shift 16, then shift 2) splits the 8 longs into two independent groups
 * of 4 (rows 0-3 and 4-7) for the remaining passes. Each group then needs
 * only 5 registers, which lets the compiler keep everything in the 68020
 * data registers. The result is identical to the order described above.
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

	// rows 0..3 -> bitplanes 7, 3, 6, 2; rows 4..7 -> bitplanes 5, 1, 4, 0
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
	// from here on, chunky points to pixel (x, y)
	chunky -= y * chunkyPitch + x;

#if defined(__amigaos3__)
	// 68020 assembly version when the planes are equally spaced (always the
	// case for Intuition screen bitmaps, interleaved or not)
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
