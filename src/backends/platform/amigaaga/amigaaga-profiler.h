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

/**
 * Statistical profiler for real/emulated Amigas: a vertical blank interrupt
 * server samples the program counter of the interrupted code (50/60 Hz).
 * Samples are appended to PROGDIR:profile.bin (big endian longs); the run
 * time address of main() is written first so that the host can map the
 * samples onto the symbols of the unstripped executable
 * (tools/profile.py).
 */
namespace AmigaAGA {

void profilerStart();
void profilerStop();
/** Writes the samples collected so far (call from the main loop). */
void profilerFlush();
/** Number of samples taken so far (to correlate with the trace log). */
uint32 profilerSampleCount();

} // End of namespace AmigaAGA

#endif
