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


#include "backends/platform/amigaaga/amigaaga-mathfix.h"

typedef unsigned long u32;
typedef unsigned long long u64;

namespace {

const u32 kSignMask = 0x80000000UL;
const u32 kInfinity = 0x7F800000UL;
const u32 kQuietNaN = 0x7FC00000UL;

/*
 * sig has the leading (implicit) bit at position 47: 24 mantissa bits in
 * 47..24, round bits in 23..0 (bit 0 is sticky). The value is
 * sig * 2^(e - 174), i.e. for a normal number e is the biased exponent.
 */
u32 roundPack(u32 sign, int e, u64 sig) {
	if (e <= 0) {
		// Denormal (or underflow to zero): scale to exponent 1
		const int shift = 1 - e;
		if (shift > 60) {
			sig = (sig != 0);
		} else {
			const u64 lost = sig & ((1ULL << shift) - 1);
			sig >>= shift;
			if (lost)
				sig |= 1;
		}
		e = 0;
	}

	u32 m = (u32)(sig >> 24);
	const u32 r = (u32)(sig & 0xFFFFFF);
	if (r > 0x800000UL || (r == 0x800000UL && (m & 1))) {
		m++;
		if (m == 0x1000000UL) {
			m >>= 1;
			e++;
		} else if (e == 0 && (m & 0x800000UL)) {
			e = 1;	// denormal rounded up to the smallest normal
		}
	}

	if (e >= 255)
		return sign | kInfinity;
	if (e == 0)
		return sign | (m & 0x7FFFFFUL);
	return sign | ((u32)e << 23) | (m & 0x7FFFFFUL);
}

/** Splits a finite non-zero value into a 24-bit significand and exponent. */
void unpack(u32 x, int &e, u32 &m) {
	e = (int)((x >> 23) & 0xFF);
	m = x & 0x7FFFFFUL;
	if (e == 0) {
		e = 1;
		while (!(m & 0x800000UL)) {
			m <<= 1;
			e--;
		}
	} else {
		m |= 0x800000UL;
	}
}

inline bool isNaN(u32 x) { return (x & 0x7FFFFFFFUL) > kInfinity; }
inline bool isInf(u32 x) { return (x & 0x7FFFFFFFUL) == kInfinity; }
inline bool isZero(u32 x) { return (x & 0x7FFFFFFFUL) == 0; }

} // End of anonymous namespace

extern "C" u32 amigaSoftSPMul(u32 a, u32 b) {
	const u32 sign = (a ^ b) & kSignMask;

	if (isNaN(a) || isNaN(b))
		return kQuietNaN;
	if (isInf(a) || isInf(b)) {
		if (isZero(a) || isZero(b))
			return kQuietNaN;
		return sign | kInfinity;
	}
	if (isZero(a) || isZero(b))
		return sign;

	int ea, eb;
	u32 ma, mb;
	unpack(a, ea, ma);
	unpack(b, eb, mb);

	u64 p = (u64)ma * mb;	// [2^46, 2^48)
	int e;
	if (p & (1ULL << 47)) {
		e = ea + eb - 126;
	} else {
		p <<= 1;
		e = ea + eb - 127;
	}
	return roundPack(sign, e, p);
}

extern "C" u32 amigaSoftSPDiv(u32 a, u32 b) {
	const u32 sign = (a ^ b) & kSignMask;

	if (isNaN(a) || isNaN(b))
		return kQuietNaN;
	if (isInf(a)) {
		if (isInf(b))
			return kQuietNaN;
		return sign | kInfinity;
	}
	if (isInf(b))
		return sign;
	if (isZero(b)) {
		if (isZero(a))
			return kQuietNaN;
		return sign | kInfinity;
	}
	if (isZero(a))
		return sign;

	int ea, eb;
	u32 ma, mb;
	unpack(a, ea, ma);
	unpack(b, eb, mb);

	const u64 num = (u64)ma << 31;
	u64 q = num / mb;	// ratio * 2^31, ratio in (0.5, 2)
	const bool inexact = (num % mb) != 0;
	int e;
	if (q & (1ULL << 31)) {
		q <<= 16;
		e = ea - eb + 127;
	} else {
		q <<= 17;
		e = ea - eb + 126;
	}
	if (inexact)
		q |= 1;
	return roundPack(sign, e, q);
}

#if defined(__amigaos3__)

#include <exec/execbase.h>
#include <exec/libraries.h>
#include <proto/exec.h>

extern struct ExecBase *SysBase;
extern struct Library *MathIeeeSingBasBase;

// Library calling convention: arguments in d0/d1, result in d0
asm(
	"	.text\n"
	"	.even\n"
	"	.globl	_amigaSPMulStub\n"
	"_amigaSPMulStub:\n"
	"	move.l	d1,-(sp)\n"
	"	move.l	d0,-(sp)\n"
	"	jsr	_amigaSoftSPMul\n"
	"	addq.l	#8,sp\n"
	"	rts\n"
	"	.globl	_amigaSPDivStub\n"
	"_amigaSPDivStub:\n"
	"	move.l	d1,-(sp)\n"
	"	move.l	d0,-(sp)\n"
	"	jsr	_amigaSoftSPDiv\n"
	"	addq.l	#8,sp\n"
	"	rts\n"
);
extern "C" void amigaSPMulStub();
extern "C" void amigaSPDivStub();

namespace AmigaAGA {

// exec SetFunction (LVO -420). The NDK 3.2 inline macro is not valid C++.
static APTR setFunction(struct Library *lib, LONG offset, APTR func) {
	register APTR d0 __asm("d0") = func;
	register struct Library *a1 __asm("a1") = lib;
	register LONG a0 __asm("a0") = offset;
	register struct ExecBase *a6 __asm("a6") = SysBase;
	__asm volatile ("jsr %%a6@(-420:W)"
					: "+d"(d0), "+a"(a1), "+a"(a0)
					: "a"(a6)
					: "d1", "cc", "memory");
	return d0;
}

static APTR s_oldMul = nullptr;
static APTR s_oldDiv = nullptr;

void mathFixInstall() {
	if (s_oldMul || !MathIeeeSingBasBase)
		return;
	if (SysBase->AttnFlags & AFF_68881)
		return;	// the FPU vectors of the library are fine

	s_oldMul = setFunction(MathIeeeSingBasBase, -78, (APTR)amigaSPMulStub);
	s_oldDiv = setFunction(MathIeeeSingBasBase, -84, (APTR)amigaSPDivStub);
}

void mathFixRemove() {
	if (!s_oldMul)
		return;

	// Only restore our own patches (someone may have patched after us)
	Forbid();
	APTR mul = setFunction(MathIeeeSingBasBase, -78, s_oldMul);
	if (mul != (APTR)amigaSPMulStub)
		setFunction(MathIeeeSingBasBase, -78, mul);
	APTR div = setFunction(MathIeeeSingBasBase, -84, s_oldDiv);
	if (div != (APTR)amigaSPDivStub)
		setFunction(MathIeeeSingBasBase, -84, div);
	Permit();
	s_oldMul = s_oldDiv = nullptr;
}

} // End of namespace AmigaAGA

#endif // __amigaos3__
