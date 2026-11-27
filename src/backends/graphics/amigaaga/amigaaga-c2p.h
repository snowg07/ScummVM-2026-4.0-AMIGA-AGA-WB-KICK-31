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


#ifndef BACKENDS_GRAPHICS_AMIGAAGA_C2P_H
#define BACKENDS_GRAPHICS_AMIGAAGA_C2P_H

#include "common/scummsys.h"

namespace AmigaAGA {

/**
 * Chunky-to-planar conversion for 8 separate (non-interleaved) bitplanes.
 *
 * Converts the rectangle [x, x + w) x [y, y + h) of an 8-bit chunky buffer
 * into the bitplanes. @p x and @p w must be multiples of 32; the chunky
 * buffer uses the same coordinates as the bitplanes.
 *
 * @param chunky       top-left of the chunky buffer (pixel 0,0)
 * @param chunkyPitch  bytes per chunky row
 * @param planes       the 8 bitplane pointers (plane 0 = least significant bit)
 * @param bytesPerRow  bytes per bitplane row
 */
void c2pRect(const byte *chunky, int chunkyPitch, byte *const planes[8], int bytesPerRow,
			 int x, int y, int w, int h);

/**
 * Same as c2pRect(), but @p src points to the first pixel of the rectangle
 * in any chunky buffer (e.g. directly in the game screen).
 */
void c2pBlock(const byte *src, int srcPitch, byte *const planes[8], int bytesPerRow,
			  int x, int y, int w, int h);

} // End of namespace AmigaAGA

#endif
