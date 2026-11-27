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

/**
 * Work around a Kickstart 3.1 bug: in mathieeesingbas.library V40 (ROM), the
 * vector table used on machines WITHOUT an FPU points IEEESPMul and
 * IEEESPDiv into the table itself, so any single precision multiply/divide
 * crashes with a line-F exception (guru 8000000B) on a stock A1200.
 *
 * On FPU-less machines the two vectors are replaced (SetFunction) with
 * software IEEE-754 routines and restored at exit.
 */
namespace AmigaAGA {

void mathFixInstall();
void mathFixRemove();

} // End of namespace AmigaAGA

/** Software IEEE-754 single precision multiply/divide (round to nearest even). */
extern "C" unsigned long amigaSoftSPMul(unsigned long a, unsigned long b);
extern "C" unsigned long amigaSoftSPDiv(unsigned long a, unsigned long b);

#endif
