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

#ifndef BACKENDS_GRAPHICS_AMIGAAGA_COPY_H
#define BACKENDS_GRAPHICS_AMIGAAGA_COPY_H

#include "common/scummsys.h"

// one piece of a game screen row: one tile column, or a part outside the
// screen (col -1). Shared with amigaaga-copy-020.S.
struct AmigaAGACopyChunk {
	int16 off;	// from the row start
	int16 len;	// at most one tile
	int16 col;	// tile column, -1 off screen
};

/*
 * Copies rows of a rect, chunk by chunk, from src to dst. A chunk of a clean
 * tile is compared first and only copied from its first difference on, which
 * marks the tile dirty. A chunk of a dirty tile or off screen is just copied.
 * dirty: flags of the first row's tile row (dirtyPitch bytes per tile row),
 * tileRow: that row's position in its tile row (tileH rows).
 * Returns nonzero if a tile became dirty.
 */
extern "C" int amigaCopyRectTiles_020(byte *dst, const byte *src, int dstPitch, int srcPitch, int rows,
									  const AmigaAGACopyChunk *chunks, int numChunks, byte *dirty,
									  int tileRow, int tileH, int dirtyPitch);

#endif
