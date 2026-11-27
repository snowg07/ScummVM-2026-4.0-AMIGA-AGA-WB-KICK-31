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


/*
 * memcpy/memmove/memset for the AmigaOS 3 AGA port (68020+).
 *
 * libnix implements memcpy() as a call to exec's CopyMem() for every size:
 * profiling SMUSH movies (Full Throttle) showed 15% of the CPU time there.
 * These versions copy 32 bits at a time after aligning the destination
 * (68020+ CPUs allow unaligned longword reads), unrolled 8 times. They
 * replace libnix's symbols at link time, like dlmalloc does for malloc.
 */

#if defined(__amigaos3__)

// Keep GCC from turning these loops back into memcpy/memset calls
#pragma GCC optimize ("no-tree-loop-distribute-patterns")

#include <stddef.h>
#include <stdint.h>

typedef uint32_t u32;
typedef uint8_t u8;

static inline void copyForward(u8 *d, const u8 *s, size_t n) {
	if (n >= 16) {
		// Align the destination to 4 bytes
		while (((uintptr_t)d & 3) != 0) {
			*d++ = *s++;
			--n;
		}
		u32 *dl = (u32 *)d;
		const u32 *sl = (const u32 *)s;
		size_t blocks = n >> 5;
		while (blocks--) {
			dl[0] = sl[0]; dl[1] = sl[1]; dl[2] = sl[2]; dl[3] = sl[3];
			dl[4] = sl[4]; dl[5] = sl[5]; dl[6] = sl[6]; dl[7] = sl[7];
			dl += 8;
			sl += 8;
		}
		size_t longs = (n >> 2) & 7;
		while (longs--)
			*dl++ = *sl++;
		d = (u8 *)dl;
		s = (const u8 *)sl;
		n &= 3;
	}
	while (n--)
		*d++ = *s++;
}

static inline void copyBackward(u8 *d, const u8 *s, size_t n) {
	d += n;
	s += n;
	if (n >= 16) {
		while (((uintptr_t)d & 3) != 0) {
			*--d = *--s;
			--n;
		}
		u32 *dl = (u32 *)d;
		const u32 *sl = (const u32 *)s;
		size_t longs = n >> 2;
		while (longs--)
			*--dl = *--sl;
		d = (u8 *)dl;
		s = (const u8 *)sl;
		n &= 3;
	}
	while (n--)
		*--d = *--s;
}

extern "C" void *memcpy(void *dst, const void *src, size_t n) {
	copyForward((u8 *)dst, (const u8 *)src, n);
	return dst;
}

extern "C" void *memmove(void *dst, const void *src, size_t n) {
	u8 *d = (u8 *)dst;
	const u8 *s = (const u8 *)src;
	if (d <= s || d >= s + n)
		copyForward(d, s, n);
	else
		copyBackward(d, s, n);
	return dst;
}

extern "C" void *memset(void *dst, int c, size_t n) {
	u8 *d = (u8 *)dst;
	if (n >= 16) {
		const u32 v = 0x01010101UL * (u8)c;
		while (((uintptr_t)d & 3) != 0) {
			*d++ = (u8)c;
			--n;
		}
		u32 *dl = (u32 *)d;
		size_t blocks = n >> 5;
		while (blocks--) {
			dl[0] = v; dl[1] = v; dl[2] = v; dl[3] = v;
			dl[4] = v; dl[5] = v; dl[6] = v; dl[7] = v;
			dl += 8;
		}
		size_t longs = (n >> 2) & 7;
		while (longs--)
			*dl++ = v;
		d = (u8 *)dl;
		n &= 3;
	}
	while (n--)
		*d++ = (u8)c;
	return dst;
}

#endif
