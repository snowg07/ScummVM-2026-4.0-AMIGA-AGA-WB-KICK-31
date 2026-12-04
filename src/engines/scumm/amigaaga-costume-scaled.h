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
//
// The same tables take the vertical clip: a row outside boundsRect is one
// that uses no destination row. So the column decoder also draws the limbs
// that are not scaled (ByleRLEDecode_Mode0/1 and their _YClip variants) and
// the scaled ones that go over the top or the bottom of the clip (the last
// loop of byleRLEDecodeFast, which tests the clip and the shadow mode for
// every pixel).
// Same output as the original, checked by test/run_costume_test.sh and
// test/run_costume_decode_test.sh.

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

// rendering is single threaded, keep the tables off the stack; one set for
// every kind of limb
static uint16 s_visible[kMaxRows + 1];
static int32 s_offDst[kMaxRows + 1], s_offMask[kMaxRows + 1];
// what the tables hold when they are those of an unscaled limb (height 0:
// something else), most limbs of a costume frame share them
static struct {
	int height, top, bottom, pitch, numStrips;
} s_unscaledTables;

// kMode1: palette entry 13 draws the shadow table (ShadowMode::Mode1),
// kIndexMask: scale indexes wrap with compData.scaleIndexMask (the _SMask
// variants). kClip: the limb goes over the top or the bottom of boundsRect,
// the way the last loop of byleRLEDecodeFast draws it: rows outside are not
// drawn, a scale of 255 keeps every row or column whatever the table says,
// the indexes always wrap (a mask of -1 changes nothing).
// Returns false, having done nothing, if the limb is too tall or the run
// byte layout is not one of the known ones.
template<bool kMode1, bool kIndexMask, bool kClip>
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

	uint16 *const visible = s_visible;
	int32 *const offDst = s_offDst, *const offMask = s_offMask;
	s_unscaledTables.height = 0;
	// destination rows above the clip (kClip)
	int rowsAbove = 0;
	{
		const byte *scaleTable = compData.scaleTable;
		int index = compData.scaleYIndex;
		int y = compData.y;
		uint16 count = 0;
		for (int r = 0; r <= _height; r++) {
			visible[r] = count;
			offDst[r] = count * pitch;
			offMask[r] = count * _numStrips;
			if (r == _height)
				break;
			if (kClip) {
				if (_scaleY == 255 || scaleTable[index++ & compData.scaleIndexMask] < _scaleY) {
					if (y < compData.boundsRect.top)
						rowsAbove++;
					else if (y < compData.boundsRect.bottom)
						count++;
					y++;
				}
			} else {
				if (scaleTable[kIndexMask ? (index & compData.scaleIndexMask) : index] < _scaleY)
					count++;
				index++;
			}
		}
	}
	const int32 dstAbove = rowsAbove * pitch, maskAbove = rowsAbove * _numStrips;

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
		c.colDst = compData.destPtr + dstAbove;
		c.colMask = compData.maskPtr + compData.x / 8 + maskAbove;
		c.flags = (7 - (compData.x & 7)) | (kMode1 ? kShadowMode : 0) | (kMode1 && !isNewColumn ? kFilterShadow : 0);
		decodeColumn(&c);

		if (--compData.skipWidth == 0)
			return true;

		isNewColumn = false;
		if ((kClip && _scaleX == 255) || compData.scaleTable[compData.scaleXIndex] < _scaleX) {
			isNewColumn = true;
			compData.x += compData.scaleXStep;
			compData.destPtr += compData.scaleXStep;
		}
		if (kIndexMask || kClip)
			compData.scaleXIndex = (compData.scaleXIndex + compData.scaleXStep) & compData.scaleIndexMask;
		else
			compData.scaleXIndex += compData.scaleXStep;
	}
}

// Limbs that are not scaled, inside boundsRect or over its top or bottom
// (ByleRLEDecode_Mode0/1 and Mode0/1_YClip): source rows [top, bottom) are
// the ones drawn. Returns false, having done nothing, in the same cases as
// decodeScaled.
template<bool kMode1>
static bool decodeUnscaled(
	BaseCostumeRenderer::ByleRLEData &compData,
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

	const int top = CLIP<int>(compData.boundsRect.top - compData.y, 0, _height);
	const int bottom = CLIP<int>(compData.boundsRect.bottom - compData.y, top, _height);

	if (s_unscaledTables.height != _height || s_unscaledTables.top != top || s_unscaledTables.bottom != bottom ||
		s_unscaledTables.pitch != pitch || s_unscaledTables.numStrips != _numStrips) {
		for (int r = 0; r <= _height; r++) {
			const int count = CLIP(r, top, bottom) - top;
			s_visible[r] = count;
			s_offDst[r] = count * pitch;
			s_offMask[r] = count * _numStrips;
		}
		s_unscaledTables.height = _height;
		s_unscaledTables.top = top;
		s_unscaledTables.bottom = bottom;
		s_unscaledTables.pitch = pitch;
		s_unscaledTables.numStrips = _numStrips;
	}
	const int32 dstAbove = top * pitch, maskAbove = top * _numStrips;

	Column c;
	c.src = _srcPtr;
	c.offDst = s_offDst + _height;
	c.offMask = s_offMask + _height;
	c.visible = s_visible + _height;
	c.palette = _palette;
	c.shadowTable = _shadowTable;
	c.height = _height;
	// as the original: a stored run continues with one row less
	c.len = compData.repLen ? compData.repLen - 1 : 0;
	c.color = compData.repColor;
	c.pitch = pitch;
	c.numStrips = _numStrips;
	c.shr = compData.shr;

	for (;;) {
		c.colDst = compData.destPtr + dstAbove;
		c.colMask = compData.maskPtr + compData.x / 8 + maskAbove;
		c.flags = (7 - (compData.x & 7)) | (kMode1 ? kShadowMode : 0);
		decodeColumn(&c);

		if (--compData.skipWidth == 0)
			return true;

		compData.x += compData.scaleXStep;
		compData.destPtr += compData.scaleXStep;
	}
}

} // End of namespace AmigaAGACostume
} // End of namespace Scumm

#endif
