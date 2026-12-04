/* Costume limbs clipped to strips (partial actor redraw): a limb drawn whole
 * against the same limb drawn again in a run of strips after the background
 * was put back there. The screen has to come out the same, every pixel.
 * Random limbs through paintCelByleRLECommon() and byleRLEDecodeFast() of
 * base-costume-optimised.cpp, the way ClassicCostumeRenderer uses them.
 * Built and run by run_costume_clip_test.sh (under vamos).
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

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
// cut out of costume.cpp and base-costume.cpp by the script
#include "costume_scaletable.inc"
#include "costume_skip.inc"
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
	kWidth = 320,
	kHeight = 200,
	kStrips = kWidth / 8,
	kGuard = 300,		// rows above and below the screen, nothing may be written there
	kRows = kHeight + 2 * kGuard
};

struct Limb {
	byte src[70000];
	int width, height;
	int numColors;
	int x, y, xMove, yMove;
	byte scaleX, scaleY;
	bool mirror;
	byte shadowMode;
	bool shadowTable;
};

static Limb s_limb;
static byte s_background[kWidth * kRows], s_whole[kWidth * kRows], s_part[kWidth * kRows];
static byte s_mask[kStrips * kRows];
static byte s_shadowTable[256];
static uint16 s_palette[256];

class ClipTestRenderer : public BaseCostumeRenderer {
public:
	ClipTestRenderer() : BaseCostumeRenderer(nullptr) {}

	void setPalette(uint16 *palette) override {}
	void setFacing(const Actor *a) override {}
	void setCostume(int costume, int shadow) override {}

	Common::Rect _dirty;	// of the last limb

	// ClassicCostumeRenderer::paintCelByleRLE(). Returns false if nothing was decoded.
	bool paint(const Limb &l, byte *screen, int clipLeft, int clipRight) {
		ByleRLEData compData;
		memset(&compData, 0, sizeof(compData));

		_out.w = kWidth;
		_out.h = kHeight;
		_out.pitch = kWidth;
		_out.setPixels(screen + kGuard * kWidth);
		_out.format = Graphics::PixelFormat::createFormatCLUT8();
		_numStrips = kStrips;
		_srcPtr = l.src;
		_width = l.width;
		_height = l.height;
		_scaleX = l.scaleX;
		_scaleY = l.scaleY;
		_drawActorToRight = l.mirror;
		_shadowMode = l.shadowMode;
		_shadowTable = l.shadowTable ? s_shadowTable : nullptr;
		memcpy(_palette, s_palette, sizeof(_palette));
		_drawTop = 0x7fffffff;
		_drawBottom = 0;
		_amigaClipLeft = clipLeft;
		_amigaClipRight = clipRight;

		compData.scaleTable = smallCostumeScaleTable;
		compData.x = l.x;
		compData.y = l.y;
		compData.scaleIndexMask = 0xff;

		bool decode = true;
		paintCelByleRLECommon(l.xMove, l.yMove, l.numColors, 128, false, false, compData, decode);
		_amigaClipLeft = _amigaClipRight = 0;
		if (!decode)
			return false;

		compData.maskPtr = s_mask + (kGuard + compData.y) * kStrips;
		byleRLEDecodeFast(compData, nullptr);
		return true;
	}

protected:
	byte drawLimb(const Actor *a, int limb) override { return 0; }

private:
	void markAsDirty(const Common::Rect &rect, ByleRLEData &compData, bool &decode) override {
		_dirty = rect;
	}
};

static ClipTestRenderer s_renderer;

static void makeLimb(int n) {
	Limb &l = s_limb;

	for (int i = 0; i < kWidth * kRows; i++)
		s_background[i] = (byte)rnd();
	const int maskDensity = rndRange(0, 3);
	for (int i = 0; i < kStrips * kRows; i++)
		s_mask[i] = maskDensity == 0 ? 0 : (rndRange(0, 3) < maskDensity ? (byte)rnd() : 0);
	// plenty of shadow colour, and a table that is not its own inverse
	for (int i = 0; i < 256; i++) {
		s_palette[i] = (rndRange(0, 3) == 0) ? 13 : (uint16)rndRange(0, 255);
		s_shadowTable[i] = (byte)(i + 1 + rndRange(0, 5));
	}

	// mostly limbs of ordinary size, now and then wide ones (more columns
	// than the scale table has entries) and low wide ones (shadows)
	const int shape = n % 8;
	if (shape == 0) {
		l.width = rndRange(120, 300);
		l.height = rndRange(1, 30);
	} else if (shape == 1) {
		l.width = rndRange(20, 120);
		l.height = rndRange(1, 6);
	} else {
		l.width = rndRange(1, 70);
		l.height = rndRange(1, 130);
	}
	l.numColors = (n % 3 == 0) ? 16 : ((n % 3 == 1) ? 32 : 64);
	const int shr = l.numColors == 16 ? 4 : (l.numColors == 32 ? 3 : 2);
	const int maxLen = (1 << shr) - 1;

	// runs down the columns; long ones so that they go over several columns
	int left = l.width * l.height;
	byte *p = l.src;
	const int runStyle = rndRange(0, 3);
	while (left > 0) {
		int len;
		if (runStyle == 0)
			len = rndRange(1, 4);
		else if (runStyle == 1)
			len = rndRange(1, 40);
		else
			len = rndRange(1, 255);
		if (len > left)
			len = left;
		const int color = (rndRange(0, 2) == 0) ? 0 : rndRange(1, l.numColors - 1);
		if (len <= maxLen) {
			*p++ = (byte)((color << shr) | len);
		} else {
			*p++ = (byte)(color << shr);
			*p++ = (byte)len;
		}
		left -= len;
	}

	l.mirror = rndRange(0, 1) != 0;
	const int scaling = rndRange(0, 5);
	if (scaling == 0) {
		l.scaleX = l.scaleY = 255;
	} else if (scaling == 1) {
		l.scaleX = (byte)rndRange(1, 254);
		l.scaleY = (byte)rndRange(1, 255);
	} else {
		// the usual: same scale both ways
		l.scaleX = l.scaleY = (byte)rndRange(20, 254);
	}
	// v6: always a shadow table; now and then without
	l.shadowTable = rndRange(0, 9) != 0;
	l.shadowMode = 0;

	// anywhere on the screen, sides and corners included
	l.x = rndRange(-40, kWidth + 40);
	l.y = rndRange(-30, kHeight + 10);
	l.xMove = rndRange(-140, 140);
	l.yMove = rndRange(-40, 40);
}

static int compare(const char *what, int n, int first, int last) {
	if (!memcmp(s_whole, s_part, sizeof(s_whole)))
		return 0;
	for (int i = 0; i < kWidth * kRows; i++) {
		if (s_whole[i] != s_part[i]) {
			const Limb &l = s_limb;
			printf("limb %d, %s, strips %d-%d: pixel %d,%d whole %d clipped %d (%dx%d at %d,%d move %d,%d scale %d/%d %s shadow %d/%d dirty %d-%d)\n",
				   n, what, first, last - 1, i % kWidth, i / kWidth - kGuard, s_whole[i], s_part[i], l.width, l.height,
				   l.x, l.y, l.xMove, l.yMove, l.scaleX, l.scaleY, l.mirror ? "mirrored" : "not mirrored",
				   l.shadowMode, l.shadowTable, s_renderer._dirty.left, s_renderer._dirty.right);
			break;
		}
	}
	return 1;
}

// Background back in strips [first, last), limb drawn again there.
static void redraw(int first, int last) {
	for (int y = 0; y < kRows; y++)
		memcpy(s_part + y * kWidth + first * 8, s_background + y * kWidth + first * 8, (last - first) * 8);
	s_renderer.paint(s_limb, s_part, first * 8, last * 8);
}

static int runLimb(int n, int &drawn) {
	memcpy(s_whole, s_background, sizeof(s_whole));
	if (!s_renderer.paint(s_limb, s_whole, 0, 0))
		return 0;
	drawn++;

	// the strips the limb is in, one more on each side
	const Common::Rect dirty = s_renderer._dirty;
	int firstStrip = dirty.left / 8 - 1, lastStrip = (dirty.right + 1) / 8 + 1;
	if (firstStrip < 0)
		firstStrip = 0;
	if (lastStrip > kStrips - 1)
		lastStrip = kStrips - 1;
	if (firstStrip > lastStrip)
		return 0;

	int bad = 0;

	// every strip on its own
	memcpy(s_part, s_whole, sizeof(s_part));
	for (int i = firstStrip; i <= lastStrip && !bad; i++) {
		redraw(i, i + 1);
		bad += compare("one strip", n, i, i + 1);
	}

	// random runs
	for (int k = 0; k < 4 && !bad; k++) {
		const int first = rndRange(firstStrip, lastStrip);
		const int last = rndRange(first + 1, lastStrip + 1);
		memcpy(s_part, s_whole, sizeof(s_part));
		redraw(first, last);
		bad += compare("run", n, first, last);
	}

	// the whole screen as one clip, strip 0 included
	if (!bad) {
		memcpy(s_part, s_whole, sizeof(s_part));
		redraw(0, kStrips);
		bad += compare("all strips", n, 0, kStrips);
	}
	return bad;
}

int main(int argc, char **argv) {
	const int limbs = argc > 1 ? atoi(argv[1]) : 3000;
	int bad = 0, drawn = 0;

	for (int n = 0; n < limbs; n++) {
		makeLimb(n);
		bad += runLimb(n, drawn);
		if (bad > 10)
			break;
	}
	printf("%d limbs, %d on screen, %d different\n", limbs, drawn, bad);
	printf(bad ? "FAILED\n" : "OK\n");
	return bad ? 1 : 0;
}
