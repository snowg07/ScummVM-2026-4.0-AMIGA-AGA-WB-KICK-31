/* Costume limbs clipped to strips (partial actor redraw): a limb drawn whole
 * against the same limb drawn in a run of strips of the bare background.
 * Inside the strips the pixels have to be those of the whole draw, outside
 * nothing may be written.
 * Random limbs through paintCelByleRLECommon() and byleRLEDecodeFast() of
 * base-costume-optimised.cpp, the way ClassicCostumeRenderer uses them.
 *
 * Two kinds of limbs the generator has to reach:
 * - a scaled limb that starts off the side of the screen with its scale index
 *   outside the table. The stock decoders read one byte before or after the
 *   table there; paintCelByleRLECommon() wraps the index. The scale table
 *   sits between two blocks of bytes that are set to 0 for one whole draw
 *   and to 255 for another: every limb has to come out the same both times;
 * - scale 255 across only, over the top or the bottom of the screen. The
 *   renderer flags those as _amigaWholeOnly and the engine never draws them
 *   in strips. They are counted here, with what a clip would have done to
 *   them.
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
	kRows = kHeight + 2 * kGuard,
	kAround = 512		// bytes before and after the scale table, more than a limb has columns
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
// s_part and s_expect are the background between two draws
static byte s_background[kWidth * kRows], s_whole[kWidth * kRows], s_part[kWidth * kRows], s_expect[kWidth * kRows];
// smallCostumeScaleTable with kAround bytes of one value on each side
static byte s_scaleTable[kAround + 256 + kAround];
static void setAround(byte value) {
	memset(s_scaleTable, value, kAround);
	memcpy(s_scaleTable + kAround, smallCostumeScaleTable, 256);
	memset(s_scaleTable + kAround + 256, value, kAround);
}
static byte s_mask[kStrips * kRows];
static bool s_wide;		// the limb is one of the wide ones cut by a side of the screen
static byte s_shadowTable[256];
static uint16 s_palette[256];

// BaseCostumeRenderer::_amigaWholeOnly; false with a tree that does not have
// it, where every limb is compared
template<class T>
static auto wholeOnly(const T &r, int) -> decltype(r._amigaWholeOnly) {
	return r._amigaWholeOnly;
}
template<class T>
static bool wholeOnly(const T &r, long) {
	return false;
}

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

		compData.scaleTable = s_scaleTable + kAround;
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

	// 0, 1: wide limbs cut by a side of the screen, 2: one scale 255, the
	// rest: limbs of ordinary size, now and then wide ones (more columns than
	// the scale table has entries) and low wide ones (shadows)
	const int kind = rndRange(0, 7);
	s_wide = kind <= 1;
	const int shape = n % 8;
	if (kind <= 1) {
		l.width = rndRange(0, 1) ? rndRange(200, 322) : rndRange(40, 322);
		l.height = rndRange(1, 50);
	} else if (kind == 2) {
		l.width = rndRange(100, 322);
		l.height = rndRange(2, 60);
	} else if (shape == 0) {
		l.width = rndRange(120, 322);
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
		l.scaleX = (byte)rndRange(1, 255);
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

	if (kind <= 1) {
		// A big actor that walks in: scaled, the limb centred on it more or
		// less, the side the columns start from off the screen. With enough
		// columns out there the scale index of the first one on the screen is
		// past the end of the table (mirrored) or before its start.
		if (l.scaleX == 255)
			l.scaleX = l.scaleY = (byte)rndRange(20, 254);
		l.xMove = rndRange(0, 3) ? -l.width / 2 + rndRange(-30, 30) : rndRange(-200, 200);
		const int half = l.width * l.scaleX / 510 + 1;
		l.x = (l.mirror ? 0 : kWidth - 1) + rndRange(-half, half);
	} else if (kind == 2) {
		// One scale 255 (kernel function 107 sets the one across only). Most
		// of them over the top or the bottom, with scale index 0 (the entry
		// 255 of the table, 128 columns from the actor) at a column on the
		// screen.
		if (rndRange(0, 2)) {
			l.scaleX = 255;
			l.scaleY = (byte)rndRange(60, 254);
		} else {
			l.scaleX = (byte)rndRange(1, 254);
			l.scaleY = 255;
		}
		if (rndRange(0, 3)) {
			l.xMove = -rndRange(129, 200);
			l.x = l.mirror ? rndRange(130, 300) : rndRange(20, 190);
			l.yMove = rndRange(-5, 5);
			l.y = rndRange(0, 1) ? rndRange(-8, 0) : rndRange(kHeight - 12, kHeight - 1);
		} else {
			l.xMove = rndRange(-200, 200);
		}
	}
	// now and then the shadow mode that draws every colour through the
	// table (the stock decoders only)
	if (l.shadowTable && rndRange(0, 5) == 0)
		l.shadowMode = 0x20;
}

static void describe() {
	const Limb &l = s_limb;
	printf(" (%dx%d at %d,%d move %d,%d scale %d/%d %s shadow %d/%d dirty %d-%d)\n", l.width, l.height,
		   l.x, l.y, l.xMove, l.yMove, l.scaleX, l.scaleY, l.mirror ? "mirrored" : "not mirrored",
		   l.shadowMode, l.shadowTable, s_renderer._dirty.left, s_renderer._dirty.right);
}

static void copyStrips(byte *dst, const byte *src, int first, int last) {
	for (int y = 0; y < kRows; y++)
		memcpy(dst + y * kWidth + first * 8, src + y * kWidth + first * 8, (last - first) * 8);
}

enum { kMaxReports = 10 };	// of each kind

// The limb in strips [first, last) of the background: the whole draw there,
// the background everywhere else. quiet: no report.
static int clip(const char *what, int n, int first, int last, bool quiet) {
	copyStrips(s_expect, s_whole, first, last);
	s_renderer.paint(s_limb, s_part, first * 8, last * 8);

	const int bad = memcmp(s_expect, s_part, sizeof(s_expect)) != 0;
	if (bad && !quiet) {
		for (int i = 0; i < kWidth * kRows; i++) {
			if (s_expect[i] != s_part[i]) {
				const int x = i % kWidth;
				printf("limb %d, %s, strips %d-%d: pixel %d,%d %s %d clipped %d background %d", n, what, first, last - 1,
					   x, i / kWidth - kGuard, (x >= first * 8 && x < last * 8) ? "whole" : "outside the clip, whole",
					   s_whole[i], s_part[i], s_background[i]);
				describe();
				break;
			}
		}
	}

	if (bad)
		memcpy(s_part, s_background, sizeof(s_part));
	else
		copyStrips(s_part, s_background, first, last);
	copyStrips(s_expect, s_background, first, last);
	return bad;
}

struct Counts {
	int drawn;
	int wide;			// wide ones cut by a side of the screen
	int wholeOnly;		// flagged by the renderer
	int clipOnly;		// of those: a clip draws it differently
	int badAround;		// the whole draw changes with the bytes around the scale table
	int badClip;		// not flagged, and a clip draws it differently
};

static void runLimb(int n, Counts &c) {
	// the bytes around the scale table: one value for this limb, the other
	// one for a second whole draw
	const byte value = rndRange(0, 1) ? 0 : 255;
	setAround(value ^ 255);
	s_renderer.paint(s_limb, s_part, 0, 0);
	setAround(value);
	memcpy(s_whole, s_background, sizeof(s_whole));
	s_renderer.amigaResetNotes();
	const bool drawn = s_renderer.paint(s_limb, s_whole, 0, 0);
	const bool flagged = wholeOnly(s_renderer, 0);
	s_renderer.amigaResetNotes();
	const Common::Rect dirty = s_renderer._dirty;

	if (!drawn)
		return;
	c.drawn++;
	if (s_wide)
		c.wide++;

	if (memcmp(s_whole, s_part, sizeof(s_whole)) != 0) {
		for (int i = 0; i < kWidth * kRows && c.badAround < kMaxReports; i++) {
			if (s_whole[i] != s_part[i]) {
				printf("limb %d, whole draw: pixel %d,%d is %d with %d around the scale table, %d with %d", n, i % kWidth,
					   i / kWidth - kGuard, s_whole[i], value, s_part[i], value ^ 255);
				describe();
				break;
			}
		}
		c.badAround++;
		return;
	}
	memcpy(s_part, s_background, sizeof(s_part));
	if (flagged)
		c.wholeOnly++;

	// the strips the limb is in, one more on each side
	int firstStrip = dirty.left / 8 - 1, lastStrip = (dirty.right + 1) / 8 + 1;
	if (firstStrip < 0)
		firstStrip = 0;
	if (lastStrip > kStrips - 1)
		lastStrip = kStrips - 1;
	if (firstStrip > lastStrip)
		return;

	const bool quiet = flagged || c.badClip >= kMaxReports;
	int bad = 0;

	// every strip on its own
	for (int i = firstStrip; i <= lastStrip && !bad; i++)
		bad += clip("one strip", n, i, i + 1, quiet);

	// random runs
	for (int k = 0; k < 4 && !bad; k++) {
		const int first = rndRange(firstStrip, lastStrip);
		const int last = rndRange(first + 1, lastStrip + 1);
		bad += clip("run", n, first, last, quiet);
	}

	// the whole screen as one clip, strip 0 included
	if (!bad)
		bad += clip("all strips", n, 0, kStrips, quiet);

	if (!flagged)
		c.badClip += bad;
	else if (bad)
		c.clipOnly++;
}

int main(int argc, char **argv) {
	const int limbs = argc > 1 ? atoi(argv[1]) : 3000;
	Counts c;
	memset(&c, 0, sizeof(c));

	for (int n = 0; n < limbs; n++) {
		// limb n is the same one whatever happened to the limbs before it
		s_seed = 12345 + (uint32)n * 2654435761u;
		makeLimb(n);
		memcpy(s_part, s_background, sizeof(s_part));
		memcpy(s_expect, s_background, sizeof(s_expect));
		runLimb(n, c);
	}
	printf("%d limbs, %d on screen, %d different: %d whole draws change with the bytes around the scale table, %d clipped draws\n",
		   limbs, c.drawn, c.badAround + c.badClip, c.badAround, c.badClip);
	printf("wide ones cut by a side: %d; whole only: %d, %d of them are drawn differently by a clip\n",
		   c.wide, c.wholeOnly, c.clipOnly);
	bool bad = c.badAround || c.badClip;
	// a run of some length has to meet both kinds
	if (!bad && limbs >= 300 && (!c.wide || !c.clipOnly)) {
		printf("no limb of one of the two kinds\n");
		bad = true;
	}
	// and the flag is for limbs that need it: nearly all of them show it
	if (!bad && c.wholeOnly > 8 && c.clipOnly * 4 < c.wholeOnly * 3) {
		printf("limbs flagged whole only that a clip draws the same\n");
		bad = true;
	}
	printf(bad ? "FAILED\n" : "OK\n");
	return bad ? 1 : 0;
}
