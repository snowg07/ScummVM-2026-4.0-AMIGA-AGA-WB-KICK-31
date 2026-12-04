/* Costume decoding, the whole of BaseCostumeRenderer::byleRLEDecodeFast():
 * the AMIGAAGA build (limbs drawn by the 68020 column decoder: scaled or not,
 * inside the clip or over its top or bottom) against the original code of
 * the same file with the AMIGAAGA shortcuts taken out. Random limbs; the
 * screen and the state left in ByleRLEData have to come out the same.
 * Built and run by run_costume_decode_test.sh (under vamos).
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#define FORBIDDEN_SYMBOL_ALLOW_ALL
#include "common/scummsys.h"
#include "common/textconsole.h"
#include "scumm/base-costume.h"
#include "scumm/util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// what base-costume-optimised.cpp wants from the rest of ScummVM
void NORETURN_PRE error(const char *s, ...) {
	va_list va;
	va_start(va, s);
	vprintf(s, va);
	va_end(va);
	printf("\n");
	exit(2);
}
void warning(const char *s, ...) {
	va_list va;
	va_start(va, s);
	vprintf(s, va);
	va_end(va);
	printf("\n");
}

namespace Scumm {
// cut out of base-costume.cpp by the script
#include "costume_skip.inc"

namespace Ref {
using Scumm::BaseCostumeRenderer;

// decodes a limb both ways: refDecode() is the original byleRLEDecodeFast(),
// newDecode() the one of the build
class TestRenderer : public BaseCostumeRenderer {
public:
	TestRenderer() : BaseCostumeRenderer(nullptr) {}

	void setPalette(uint16 *palette) override {}
	void setFacing(const Actor *a) override {}
	void setCostume(int costume, int shadow) override {}

	void setup(const byte *src, int height, byte scaleX, byte scaleY, byte shadowMode, const byte *shadowTable,
			   const uint16 *palette, int pitch, int numStrips) {
		_out.w = 320;
		_out.h = 200;
		_out.pitch = pitch;
		_out.format = Graphics::PixelFormat::createFormatCLUT8();
		_numStrips = numStrips;
		_srcPtr = src;
		_height = height;
		_scaleX = scaleX;
		_scaleY = scaleY;
		_shadowMode = shadowMode;
		_shadowTable = const_cast<byte *>(shadowTable);
		memcpy(_palette, palette, sizeof(_palette));
	}

	void refDecode(ByleRLEData &compData, const byte *xmap);
	void newDecode(ByleRLEData &compData) { byleRLEDecodeFast(compData, nullptr); }

protected:
	byte drawLimb(const Actor *a, int limb) override { return 0; }

private:
	void markAsDirty(const Common::Rect &rect, ByleRLEData &compData, bool &decode) override {}
};

// the original decoders and byleRLEDecodeFast() (here TestRenderer::refDecode),
// cut out of base-costume-optimised.cpp by the script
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

enum {
	kPitch = 336,
	kStrips = 42,
	kHeight = 200,
	kGuard = 620,		// rows above and below the screen, nothing may be written there
	kRows = kHeight + 2 * kGuard
};

enum Kind {
	kUnscaled,			// ByleRLEDecode_Mode0/1
	kUnscaledClipped,	// ByleRLEDecode_Mode0/1_YClip
	kScaled,			// ByleRLEDecode_Scaled_*
	kScaledClipped,		// the last loop of byleRLEDecodeFast()
	kNumKinds
};
static const char *const s_kindNames[kNumKinds] = { "not scaled", "not scaled, clipped", "scaled", "scaled, clipped" };

struct Case {
	byte dest[kPitch * kRows];
	byte maskBuf[kStrips * kRows];
	byte scaleTable[1024];
	byte src[40000];
	uint16 palette[256];
	byte shadowTable[256];
	BaseCostumeRenderer::ByleRLEData data;
	byte scaleX, scaleY;
	byte shadowMode;
	bool hasShadowTable;
	int height;
};

static Case s_case;
static byte s_destRef[kPitch * kRows], s_destNew[kPitch * kRows];
static Ref::TestRenderer s_renderer;

// destination rows of the limb, the way paintCelByleRLECommon() counts them
static int scaledHeight(const Case &c) {
	if (c.scaleX == 255 && c.scaleY == 255)
		return c.height;
	int rows = 0, j = c.data.scaleYIndex;
	for (int i = 0; i < c.height; i++) {
		if (c.scaleTable[j++ & c.data.scaleIndexMask] < c.scaleY)
			rows++;
	}
	return rows;
}

// false: no limb of this kind came out, try again
static bool makeCase(Kind kind, int n) {
	Case &c = s_case;
	for (int i = 0; i < kPitch * kRows; i++)
		c.dest[i] = (byte)rnd();
	// mostly empty z-buffer, sometimes busy
	const int maskDensity = rndRange(0, 3);
	for (int i = 0; i < kStrips * kRows; i++)
		c.maskBuf[i] = maskDensity == 0 ? 0 : (rndRange(0, 3) < maskDensity ? (byte)rnd() : 0);
	for (int i = 0; i < 1024; i++)
		c.scaleTable[i] = (byte)rnd();
	// plenty of 255: a scale of 255 does not mean the same in every decoder
	for (int i = 0; i < 40; i++)
		c.scaleTable[rndRange(0, 1023)] = 255;
	for (int i = 0; i < 256; i++) {
		c.palette[i] = (rndRange(0, 7) == 0) ? 13 : (uint16)rndRange(0, 255);
		c.shadowTable[i] = (byte)(i + 1 + rndRange(0, 5));
	}

	// Mode0 (no shadow table), Mode1, and now and then Classic, which the
	// column decoder leaves to the original code (where the original has a
	// decoder for it that does not warn at every limb)
	const int mode = rndRange(0, 9);
	c.hasShadowTable = mode >= 4;
	c.shadowMode = (mode == 9 && (kind == kUnscaled || kind == kScaledClipped)) ? 0x20 : 0;

	BaseCostumeRenderer::ByleRLEData &d = c.data;
	memset(&d, 0, sizeof(d));
	// the three run byte layouts: 32, 16 and 64 colors
	d.shr = 2 + n % 3;
	d.mask = (1 << d.shr) - 1;

	const bool scaled = kind == kScaled || kind == kScaledClipped;
	const bool clipped = kind == kUnscaledClipped || kind == kScaledClipped;
	c.height = rndRange(1, 200);
	if (rndRange(0, 9) == 0)
		c.height = rndRange(1, 3);
	else if (rndRange(0, 9) == 0)
		c.height = rndRange(200, 400);
	if (!scaled) {
		c.scaleX = c.scaleY = 255;
	} else {
		// one of the two can be 255
		const int which = rndRange(0, 5);
		c.scaleX = which == 0 ? 255 : (byte)rndRange(1, 254);
		c.scaleY = which == 1 ? 255 : (byte)rndRange(1, 254);
	}
	d.scaleXStep = rndRange(0, 1) ? 1 : -1;
	d.skipWidth = rndRange(1, 60);
	d.x = d.scaleXStep > 0 ? rndRange(0, 259) : rndRange(60, 319);
	d.scaleTable = c.scaleTable;
	// the classic costumes wrap the indexes at 256, the others do not wrap
	d.scaleIndexMask = rndRange(0, 2) ? 0xFF : -1;
	if (d.scaleIndexMask != -1) {
		d.scaleXIndex = rndRange(0, 255);
		d.scaleYIndex = rndRange(0, 255);
	} else {
		// unmasked indexes only move one way: keep them inside the table
		d.scaleXIndex = rndRange(100, 900);
		d.scaleYIndex = rndRange(0, 500);
	}

	// the clip: the screen, or a part of it
	d.boundsRect = Common::Rect(0, 0, 320, kHeight);
	if (rndRange(0, 3) == 0) {
		d.boundsRect.top = rndRange(0, 80);
		d.boundsRect.bottom = rndRange(d.boundsRect.top + 1, kHeight);
	}
	const int rows = scaledHeight(c);
	const int clipHeight = d.boundsRect.bottom - d.boundsRect.top;
	if (!clipped) {
		if (rows > clipHeight)
			return false;
		d.y = rndRange(d.boundsRect.top, d.boundsRect.bottom - rows);
	} else {
		// over the top, over the bottom or both, at least one row of the
		// limb's rect inside (paintCelByleRLECommon() draws no others)
		if (rows < 1 || (rows == 1 && clipHeight > 1))
			return false;
		for (int tries = 0;; tries++) {
			if (tries == 50)
				return false;
			d.y = rndRange(d.boundsRect.top - rows + 1, d.boundsRect.bottom - 1);
			if (d.y < d.boundsRect.top || d.y + rows > d.boundsRect.bottom)
				break;
		}
	}
	d.scaledHeight = rows;
	d.destPtr = c.dest + (kGuard + d.y) * kPitch + d.x;
	d.maskPtr = c.maskBuf + (kGuard + d.y) * kStrips;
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
	if (need > 0)
		return false;
	while (pos < (int)sizeof(c.src))
		c.src[pos++] = 0x01;
	return true;
}

static void decode(bool ref, BaseCostumeRenderer::ByleRLEData &d, byte *dest) {
	const Case &c = s_case;
	d.destPtr = dest + (c.data.destPtr - c.dest);
	s_renderer.setup(c.src, c.height, c.scaleX, c.scaleY, c.shadowMode, c.hasShadowTable ? c.shadowTable : nullptr,
					 c.palette, kPitch, kStrips);
	if (ref)
		s_renderer.refDecode(d, nullptr);
	else
		s_renderer.newDecode(d);
}

static int runCase(Kind kind, int n) {
	const Case &c = s_case;
	BaseCostumeRenderer::ByleRLEData dRef = c.data, dNew = c.data;
	memcpy(s_destRef, c.dest, sizeof(s_destRef));
	memcpy(s_destNew, c.dest, sizeof(s_destNew));
	decode(true, dRef, s_destRef);
	decode(false, dNew, s_destNew);

	int bad = 0;
	if (memcmp(s_destRef, s_destNew, sizeof(s_destRef))) {
		for (int i = 0; i < kPitch * kRows; i++) {
			if (s_destRef[i] != s_destNew[i]) {
				printf("%s, case %d: pixel %d,%d ref %d new %d (height %d at y %d, clip %d-%d, scale %d/%d, shadow %d/%d, index mask %d)\n",
					   s_kindNames[kind], n, i % kPitch, i / kPitch - kGuard, s_destRef[i], s_destNew[i], c.height, c.data.y,
					   c.data.boundsRect.top, c.data.boundsRect.bottom, c.scaleX, c.scaleY, c.shadowMode, c.hasShadowTable,
					   c.data.scaleIndexMask);
				break;
			}
		}
		bad = 1;
	}
	if (dRef.x != dNew.x || dRef.skipWidth != dNew.skipWidth || dRef.scaleXIndex != dNew.scaleXIndex ||
		(dRef.destPtr - s_destRef) != (dNew.destPtr - s_destNew)) {
		printf("%s, case %d: state differs: x %d/%d skip %d/%d sxi %d/%d\n", s_kindNames[kind], n, dRef.x, dNew.x,
			   dRef.skipWidth, dNew.skipWidth, dRef.scaleXIndex, dNew.scaleXIndex);
		bad = 1;
	}
	// the original has to keep inside the clip as well, or the test is wrong
	if (memcmp(s_destRef, c.dest, kGuard * kPitch) ||
		memcmp(s_destRef + (kGuard + kHeight) * kPitch, c.dest + (kGuard + kHeight) * kPitch, kGuard * kPitch)) {
		printf("%s, case %d: the original wrote outside the screen\n", s_kindNames[kind], n);
		bad = 1;
	}
	return bad;
}

int main(int argc, char **argv) {
	const int cases = argc > 1 ? atoi(argv[1]) : 400;
	int failures = 0;
	// unbuffered: what was printed stays if a decoder runs wild
	setvbuf(stdout, nullptr, _IONBF, 0);
	for (int k = 0; k < kNumKinds; k++) {
		int bad = 0, done = 0;
		for (int n = 0; done < cases && n < cases * 20; n++) {
			if (!makeCase((Kind)k, n))
				continue;
			done++;
			bad += runCase((Kind)k, n);
			if (bad > 5)
				break;
		}
		printf("%-20s %d cases, %d different\n", s_kindNames[k], done, bad);
		failures += bad + (done < cases);
	}

	// speed, same limb many times (clock() ticks are coarse under vamos, so
	// this is only a rough comparison): a limb with a shadow table that is
	// not scaled and goes over the bottom of the screen
	const int loops = argc > 2 ? atoi(argv[2]) : 20;
	s_seed = 777;
	while (!makeCase(kUnscaledClipped, 1) || !s_case.hasShadowTable || s_case.shadowMode)
		;
	Case &c = s_case;
	c.height = 120;
	c.data.boundsRect = Common::Rect(0, 0, 320, kHeight);
	c.data.y = 110;
	c.data.scaledHeight = c.height;
	c.data.skipWidth = 40;
	c.data.scaleXStep = 1;
	c.data.x = 100;
	c.data.destPtr = c.dest + (kGuard + c.data.y) * kPitch + c.data.x;
	c.data.maskPtr = c.maskBuf + (kGuard + c.data.y) * kStrips;
	clock_t t[3];
	for (int pass = 0; pass < 2; pass++) {
		t[pass] = clock();
		for (int i = 0; i < loops; i++) {
			BaseCostumeRenderer::ByleRLEData d = c.data;
			decode(pass == 0, d, c.dest);
		}
	}
	t[2] = clock();
	printf("speed (%d limbs 40x120, not scaled, 90 rows inside): original %ld, new %ld clock ticks\n", loops,
		   (long)(t[1] - t[0]), (long)(t[2] - t[1]));

	printf(failures ? "FAILED\n" : "OK\n");
	return failures ? 1 : 0;
}
