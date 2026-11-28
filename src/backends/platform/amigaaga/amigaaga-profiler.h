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


#ifndef PLATFORM_AMIGAAGA_PROFILER_H
#define PLATFORM_AMIGAAGA_PROFILER_H

#include "common/scummsys.h"

/*
 * PC sampling profiler, real or emulated Amiga. A VERTB server grabs the
 * interrupted PC at 50/60 Hz. PROGDIR:profile.bin gets big endian longs,
 * "PROF" and &main first so tools/profile.py can map the samples onto the
 * unstripped binary.
 */
namespace AmigaAGA {

void profilerStart();
void profilerStop();
// writes out new samples, main task only (stdio)
void profilerFlush();
// sample count, printed in the trace log to line the two up
uint32 profilerSampleCount();

} // End of namespace AmigaAGA

#endif
