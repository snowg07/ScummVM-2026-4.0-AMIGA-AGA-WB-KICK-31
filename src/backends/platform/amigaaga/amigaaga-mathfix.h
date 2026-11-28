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


#ifndef PLATFORM_AMIGAAGA_MATHFIX_H
#define PLATFORM_AMIGAAGA_MATHFIX_H

/*
 * Kickstart 3.1 bug: in the ROM mathieeesingbas.library V40 the vectors used
 * without FPU have IEEESPMul/IEEESPDiv pointing into the table itself. Any
 * float mul/div on a stock A1200 dies with a line-F (guru 8000000B).
 * No FPU: both get SetFunction()ed to soft IEEE code, restored at exit.
 */
namespace AmigaAGA {

void mathFixInstall();
void mathFixRemove();

} // End of namespace AmigaAGA

// IEEE single mul/div in C, round to nearest even
extern "C" unsigned long amigaSoftSPMul(unsigned long a, unsigned long b);
extern "C" unsigned long amigaSoftSPDiv(unsigned long a, unsigned long b);

#endif
