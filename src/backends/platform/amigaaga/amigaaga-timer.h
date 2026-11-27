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


#ifndef PLATFORM_AMIGAAGA_TIMER_H
#define PLATFORM_AMIGAAGA_TIMER_H

#include "common/scummsys.h"

/**
 * Thin wrapper around timer.device (UNIT_MICROHZ), kept in its own
 * translation unit so that <devices/timer.h> never meets <sys/time.h>.
 */
namespace AmigaAGA {

bool timerOpen();
void timerClose();
bool timerIsOpen();

/** Milliseconds elapsed since timerOpen() (0 if the timer is not open). */
uint32 timerMillis();

/**
 * Sleeps for up to @p msecs milliseconds without busy waiting. Returns early
 * if one of @p extraSignals arrives; the received extra signals are returned
 * (and stay set, so their owners still see them).
 */
uint32 timerWait(uint32 msecs, uint32 extraSignals);

} // End of namespace AmigaAGA

#endif
