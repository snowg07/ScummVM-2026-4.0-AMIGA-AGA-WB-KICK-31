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

/*
 * c2p of [x, x+w) x [y, y+h) into 8 bitplanes, x and w multiples of 32.
 * chunky is pixel 0,0 of a buffer laid out like the planes, planes[0] is
 * the lsb plane, bytesPerRow is per plane row.
 */
void c2pRect(const byte *chunky, int chunkyPitch, byte *const planes[8], int bytesPerRow,
			 int x, int y, int w, int h);

// like c2pRect(), but src is the rect's first pixel in any chunky buffer,
// e.g. right in the game screen
void c2pBlock(const byte *src, int srcPitch, byte *const planes[8], int bytesPerRow,
			  int x, int y, int w, int h);

} // End of namespace AmigaAGA

#endif
