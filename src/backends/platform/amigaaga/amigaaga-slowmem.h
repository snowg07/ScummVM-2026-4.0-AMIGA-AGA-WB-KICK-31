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


#ifndef PLATFORM_AMIGAAGA_SLOWMEM_H
#define PLATFORM_AMIGAAGA_SLOWMEM_H

/*
 * AmigaOS 3 AGA: big buffers only accessed at audio rate are allocated from
 * chip RAM first (see amigaaga-dlmalloc.cpp), keeping fast RAM for video.
 * Used by the SCUMM engine (iMuse Digital, SMUSH audio) under AMIGAAGA.
 */
extern "C" void *amigaSlowAlloc(unsigned long size);
extern "C" void amigaSlowFree(void *ptr);

#endif
