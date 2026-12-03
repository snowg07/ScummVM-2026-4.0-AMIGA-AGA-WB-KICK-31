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

// AmigaOS 3 AGA port: scaled costume decoding (ByleRLEDecode_Scaled_Mode0/1,
// with and without the scale index mask) for a 68020.
//
// The original tests the vertical scale table for every pixel of every
// column. Within one call that test only depends on the row, so it is done
// once per call: visible[r] = destination rows used by source rows 0..r-1,
// with the matching destination and z-buffer offsets. A run of one color
// then covers visible[end] - visible[start] consecutive destination rows:
// a transparent run only moves the row counter, an opaque or shadow run is a
// short loop that tests the z-buffer mask. The runs of one column are
// decoded by amigaCostumeColumn_020 (amigaaga-costume.S), the C below does
// the same and is used when the assembly is not built.
// Same output as the original, checked by test/run_costume_test.sh.

#ifndef SCUMM_AMIGAAGA_COSTUME_SCALED_H
#define SCUMM_AMIGAAGA_COSTUME_SCALED_H

#include "scumm/base-costume.h"

namespace Scumm {
namespace AmigaAGACostume {

// costume limbs are much smaller, taller ones use the original code
enum { kMaxRows = 512 };

// one column: shared with amigaaga-costume.S, keep the offsets in step.
// The tables point at their entry for the last row (row - height counts up
// to 0, so the assembly needs no separate end test).
struct Column {
	const byte *src;		// 0   run stream, in/out
	byte *colDst;			// 4   destination of row 0
	const byte *colMask;	// 8   z-buffer byte of row 0
	const int32 *offDst;	// 12  &(visible[r] * pitch)[height]
	const int32 *offMask;	// 16  &(visible[r] * numStrips)[height]
	const uint16 *visible;	// 20  &visible[height]
	const uint16 *palette;	// 24
	const byte *shadowTable; // 28
	int32 height;			// 32
	int32 len;				// 36  rows left in the current run, in/out
	int32 color;			// 40  color of the current run, in/out
	uint32 flags;			// 44  bits 0-2 z-buffer bit of the column, kShadowMode, kFilterShadow
	int32 pitch;			// 48
	int32 numStrips;		// 52
	byte shr;				// 56  2, 3 or 4, the run length mask is (1 << shr) - 1
};

static const uint32 kShadowMode = 0x40000000;	// palette entry 13 = shadow (Mode1)
static const uint32 kFilterShadow = 0x80000000;	// shadow mode and the column repeats the previous one

#if defined(USE_AMIGAAGA_COSTUME_ASM) && !defined(AMIGAAGA_COSTUME_C_ONLY)
extern "C" void amigaCostumeColumn_020(Column *c);
#define decodeColumn amigaCostumeColumn_020
#else
static void decodeColumn(Column *c) {
	const byte *src = c->src;
	int len = c->len;
	uint color = c->color;
	const uint16 *visible = c->visible - c->height;
	const int32 *offDst = c->offDst - c->height;
	const int32 *offMask = c->offMask - c->height;
	const byte rleMask = (1 << c->shr) - 1;
	const byte maskbit = 1 << (c->flags & 7);
	int row = 0;
	for (;;) {
		if (len == 0) {
			len = *src++;
			color = len >> c->shr;
			len &= rleMask;
			if (!len)
				len = *src++;
			if (!len)
				continue;	// malformed data (the original would run 256 rows)
			if (color && (c->flags & kFilterShadow) && c->palette[color] == 13)
				color = 0;
		}
		int batch = c->height - row;
		if (len < batch)
			batch = len;
		len -= batch;
		const int start = row;
		row += batch;
		if (color) {
			int n = visible[row] - visible[start];
			if (n) {
				byte *dst = c->colDst + offDst[start];
				const byte *mask = c->colMask + offMask[start];
				const uint16 pcolor = c->palette[color];
				if ((c->flags & kShadowMode) && pcolor == 13) {
					do {
						if (!(*mask & maskbit))
							*dst = c->shadowTable[*dst];
						dst += c->pitch;
						mask += c->numStrips;
					} while (--n);
				} else {
					do {
						if (!(*mask & maskbit))
							*dst = (byte)pcolor;
						dst += c->pitch;
						mask += c->numStrips;
					} while (--n);
				}
			}
		}
		if (row == c->height)
			break;
	}
	c->src = src;
	c->len = len;
	c->color = color;
}
#endif

// kMode1: palette entry 13 draws the shadow table (ShadowMode::Mode1),
// kIndexMask: scale indexes wrap with compData.scaleIndexMask (the _SMask
// variants). Returns false, having done nothing, if the limb is too tall or
// the run byte layout is not one of the known ones.
template<bool kMode1, bool kIndexMask>
static bool decodeScaled(
	BaseCostumeRenderer::ByleRLEData &compData,
	const byte _scaleX,
	const byte _scaleY,
	const int _height,
	const int pitch,
	const int _numStrips,
	const byte *_srcPtr,
	const byte *_shadowTable,
	const uint16 *_palette) {

	if (_height <= 0 || _height > kMaxRows)
		return false;
	if (compData.shr < 2 || compData.shr > 4 || compData.mask != (1 << compData.shr) - 1)
		return false;

	// rendering is single threaded, keep the tables off the stack
	static uint16 visible[kMaxRows + 1];
	static int32 offDst[kMaxRows + 1], offMask[kMaxRows + 1];
	{
		const byte *scaleTable = compData.scaleTable;
		int index = compData.scaleYIndex;
		uint16 count = 0;
		for (int r = 0; r <= _height; r++) {
			visible[r] = count;
			offDst[r] = count * pitch;
			offMask[r] = count * _numStrips;
			if (r < _height && scaleTable[kIndexMask ? (index & compData.scaleIndexMask) : index] < _scaleY)
				count++;
			index++;
		}
	}

	Column c;
	c.src = _srcPtr;
	c.offDst = offDst + _height;
	c.offMask = offMask + _height;
	c.visible = visible + _height;
	c.palette = _palette;
	c.shadowTable = _shadowTable;
	c.height = _height;
	// as the original: a stored run continues with one row less
	c.len = compData.repLen ? compData.repLen - 1 : 0;
	c.color = compData.repColor;
	c.pitch = pitch;
	c.numStrips = _numStrips;
	c.shr = compData.shr;

	bool isNewColumn = true;
	for (;;) {
		c.colDst = compData.destPtr;
		c.colMask = compData.maskPtr + compData.x / 8;
		c.flags = (7 - (compData.x & 7)) | (kMode1 ? kShadowMode : 0) | (kMode1 && !isNewColumn ? kFilterShadow : 0);
		decodeColumn(&c);

		if (--compData.skipWidth == 0)
			return true;

		isNewColumn = false;
		if (compData.scaleTable[compData.scaleXIndex] < _scaleX) {
			isNewColumn = true;
			compData.x += compData.scaleXStep;
			compData.destPtr += compData.scaleXStep;
		}
		if (kIndexMask)
			compData.scaleXIndex = (compData.scaleXIndex + compData.scaleXStep) & compData.scaleIndexMask;
		else
			compData.scaleXIndex += compData.scaleXStep;
	}
}

} // End of namespace AmigaAGACostume
} // End of namespace Scumm

#endif
