/* Scaled costume decoding: AmigaAGACostume::decodeScaled against the four
 * original ByleRLEDecode_Scaled_* functions, on random limbs. Built and run
 * by run_costume_test.sh (under vamos, so the 68020 assembly is used).
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#define FORBIDDEN_SYMBOL_ALLOW_ALL
#include "common/scummsys.h"
#include "scumm/base-costume.h"
#include "scumm/util.h"
#include "scumm/amigaaga-costume-scaled.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

namespace Scumm {
namespace Ref {
using Scumm::BaseCostumeRenderer;
// the original functions, cut out of base-costume-optimised.cpp by the script
#include "costume_ref.inc"
} // End of namespace Ref
} // End of namespace Scumm

using namespace Scumm;

static uint32 s_seed = 12345;
static uint32 rnd() {
	s_seed = s_seed * 1103515245u + 12345u;
	return s_seed >> 8;
}
static int rndRange(int lo, int hi) {	// inclusive
	return lo + (int)(rnd() % (uint32)(hi - lo + 1));
}

enum { kPitch = 336, kRows = 260, kStrips = 42 };

struct Case {
	byte dest[kPitch * kRows];
	byte maskBuf[kStrips * kRows];
	byte scaleTable[1024];
	byte src[8192];
	uint16 palette[256];
	byte shadowTable[256];
	BaseCostumeRenderer::ByleRLEData data;
	byte scaleX, scaleY;
	int height;
};

static Case s_case;
static byte s_destRef[kPitch * kRows], s_destNew[kPitch * kRows];

typedef void (*RefFunc)(BaseCostumeRenderer::ByleRLEData *, const byte, const byte, const int, const int, const int,
						const byte *, const byte *, const uint16 *);
typedef bool (*NewFunc)(BaseCostumeRenderer::ByleRLEData &, const byte, const byte, const int, const int, const int,
						const byte *, const byte *, const uint16 *);

static void makeCase(bool indexMask, int variantSeed) {
	Case &c = s_case;
	for (int i = 0; i < kPitch * kRows; i++)
		c.dest[i] = (byte)rnd();
	// mostly empty z-buffer, sometimes busy
	const int maskDensity = rndRange(0, 3);
	for (int i = 0; i < kStrips * kRows; i++)
		c.maskBuf[i] = maskDensity == 0 ? 0 : (rndRange(0, 3) < maskDensity ? (byte)rnd() : 0);
	for (int i = 0; i < 1024; i++)
		c.scaleTable[i] = (byte)rnd();
	for (int i = 0; i < 256; i++) {
		c.palette[i] = (rndRange(0, 7) == 0) ? 13 : (uint16)rndRange(0, 255);
		c.shadowTable[i] = (byte)rnd();
	}

	BaseCostumeRenderer::ByleRLEData &d = c.data;
	memset(&d, 0, sizeof(d));
	// the three run byte layouts: 32, 16 and 64 colors
	d.shr = 3 + variantSeed % 3;
	if (d.shr == 5)
		d.shr = 2;
	d.mask = (1 << d.shr) - 1;
	c.height = rndRange(1, 200);
	if (rndRange(0, 9) == 0)
		c.height = rndRange(1, 3);
	c.scaleX = (byte)rndRange(1, 254);
	c.scaleY = (byte)rndRange(1, 254);
	d.scaleXStep = rndRange(0, 1) ? 1 : -1;
	d.skipWidth = rndRange(1, 60);
	d.x = d.scaleXStep > 0 ? rndRange(0, 260) : rndRange(70, 319);
	d.y = rndRange(0, kRows - 1 - c.height);
	d.boundsRect = Common::Rect(0, 0, 320, 200);
	d.boundsRect.left = -1000;
	d.boundsRect.right = 1000;
	d.scaleTable = c.scaleTable;
	d.scaleIndexMask = indexMask ? (rndRange(0, 1) ? 0xFF : 0x7F) : -1;
	d.scaleXIndex = rndRange(0, 255);
	d.scaleYIndex = rndRange(0, 255);
	if (indexMask) {
		d.scaleXIndex &= d.scaleIndexMask;
		d.scaleYIndex &= d.scaleIndexMask;
	} else {
		// unmasked indexes only grow: keep them inside the table
		d.scaleXIndex = rndRange(0, 255);
		if (d.scaleXStep < 0)
			d.scaleXIndex += 128;
		d.scaleYIndex = rndRange(0, 255);
	}
	d.destPtr = c.dest + d.y * kPitch + d.x;
	d.maskPtr = c.maskBuf + d.y * kStrips;
	d.repLen = rndRange(0, 3) == 0 ? (byte)rndRange(1, 40) : 0;
	d.repColor = (byte)rndRange(0, 255 >> d.shr);

	// run stream long enough for skipWidth columns, no zero run lengths
	int need = d.skipWidth * c.height + 64, pos = 0;
	const int longRuns = rndRange(0, 2);
	while (need > 0 && pos < (int)sizeof(c.src) - 2) {
		byte b = (byte)rnd();
		int len = b & d.mask;
		if (rndRange(0, 4) < longRuns)
			len = 0;	// extended length byte
		b = (byte)((b & ~d.mask) | len);
		c.src[pos++] = b;
		if (!len) {
			len = rndRange(1, 255);
			c.src[pos++] = (byte)len;
		}
		need -= len;
	}
	while (pos < (int)sizeof(c.src))
		c.src[pos++] = 0x01;
}

static int runCase(RefFunc ref, NewFunc fresh, const char *name, int n) {
	Case &c = s_case;
	BaseCostumeRenderer::ByleRLEData dRef = c.data, dNew = c.data;
	memcpy(s_destRef, c.dest, sizeof(s_destRef));
	memcpy(s_destNew, c.dest, sizeof(s_destNew));
	dRef.destPtr = s_destRef + (c.data.destPtr - c.dest);
	dNew.destPtr = s_destNew + (c.data.destPtr - c.dest);

	ref(&dRef, c.scaleX, c.scaleY, c.height, kPitch, kStrips, c.src, c.shadowTable, c.palette);
	if (!fresh(dNew, c.scaleX, c.scaleY, c.height, kPitch, kStrips, c.src, c.shadowTable, c.palette)) {
		printf("%s case %d: new code refused height %d\n", name, n, c.height);
		return 1;
	}

	int bad = 0;
	if (memcmp(s_destRef, s_destNew, sizeof(s_destRef))) {
		for (int i = 0; i < kPitch * kRows; i++) {
			if (s_destRef[i] != s_destNew[i]) {
				printf("%s case %d: pixel %d,%d ref %d new %d (height %d scale %d/%d)\n", name, n, i % kPitch, i / kPitch,
					   s_destRef[i], s_destNew[i], c.height, c.scaleX, c.scaleY);
				break;
			}
		}
		bad = 1;
	}
	if (dRef.x != dNew.x || dRef.skipWidth != dNew.skipWidth || dRef.scaleXIndex != dNew.scaleXIndex ||
		(dRef.destPtr - s_destRef) != (dNew.destPtr - s_destNew)) {
		printf("%s case %d: state differs: x %d/%d skip %d/%d sxi %d/%d\n", name, n, dRef.x, dNew.x,
			   dRef.skipWidth, dNew.skipWidth, dRef.scaleXIndex, dNew.scaleXIndex);
		bad = 1;
	}
	return bad;
}

int main(int argc, char **argv) {
	const int cases = argc > 1 ? atoi(argv[1]) : 2000;
	struct Variant {
		const char *name;
		RefFunc ref;
		NewFunc fresh;
		bool indexMask;
	} variants[] = {
		{ "Scaled_Mode0", Ref::ByleRLEDecode_Scaled_Mode0, AmigaAGACostume::decodeScaled<false, false, false>, false },
		{ "Scaled_Mode0_SMask", Ref::ByleRLEDecode_Scaled_Mode0_SMask, AmigaAGACostume::decodeScaled<false, true, false>, true },
		{ "Scaled_Mode1", Ref::ByleRLEDecode_Scaled_Mode1, AmigaAGACostume::decodeScaled<true, false, false>, false },
		{ "Scaled_Mode1_SMask", Ref::ByleRLEDecode_Scaled_Mode1_SMask, AmigaAGACostume::decodeScaled<true, true, false>, true },
	};
	int failures = 0;
	for (const Variant &v : variants) {
		int bad = 0;
		for (int n = 0; n < cases; n++) {
			makeCase(v.indexMask, n);
			bad += runCase(v.ref, v.fresh, v.name, n);
			if (bad > 5)
				break;
		}
		printf("%-20s %d cases, %d different\n", v.name, cases, bad);
		failures += bad;
	}

	// speed, same limb many times (clock() ticks are coarse under vamos, so
	// this is only a rough comparison)
	s_seed = 777;
	makeCase(true, 1);
	s_case.height = 100;
	s_case.data.skipWidth = 40;
	s_case.data.x = 100;
	s_case.data.destPtr = s_case.dest + s_case.data.y * kPitch + 100;
	const int loops = argc > 2 ? atoi(argv[2]) : 200;
	clock_t t0 = clock();
	for (int i = 0; i < loops; i++) {
		BaseCostumeRenderer::ByleRLEData d = s_case.data;
		Ref::ByleRLEDecode_Scaled_Mode1_SMask(&d, 128, 128, s_case.height, kPitch, kStrips, s_case.src, s_case.shadowTable, s_case.palette);
	}
	clock_t t1 = clock();
	for (int i = 0; i < loops; i++) {
		BaseCostumeRenderer::ByleRLEData d = s_case.data;
		AmigaAGACostume::decodeScaled<true, true, false>(d, 128, 128, s_case.height, kPitch, kStrips, s_case.src, s_case.shadowTable, s_case.palette);
	}
	clock_t t2 = clock();
	printf("speed (%d limbs 40x100 at 50%%): original %ld, new %ld clock ticks\n", loops, (long)(t1 - t0), (long)(t2 - t1));

	printf(failures ? "FAILED\n" : "OK\n");
	return failures ? 1 : 0;
}
