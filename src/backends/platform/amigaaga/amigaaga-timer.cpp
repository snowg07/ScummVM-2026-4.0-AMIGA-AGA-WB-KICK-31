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


#include "backends/platform/amigaaga/amigaaga-timer.h"

#include <exec/types.h>
#include <exec/io.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>

// ours, opened by hand, so libnix doesn't auto-open anything at startup
struct Device *TimerBase = nullptr;

namespace AmigaAGA {

static struct MsgPort *s_timerPort = nullptr;
static struct TimeRequest *s_timerReq = nullptr;
static struct TimeVal s_startTime;

// The E clock only counts up. The system time (GetSysTime) jumps when the
// clock is set, by a time server program say, and the game's time with it.
// State for timerMillis(): ticks per second, the last reading, whole
// seconds and the ticks left over since timerOpen().
static ULONG s_eFreq = 0;
static ULONG s_eLast = 0;
static uint32 s_eSecs = 0;
static ULONG s_eTicks = 0;
static bool s_requestPending = false;

bool timerOpen() {
	if (TimerBase)
		return true;

	s_timerPort = CreateMsgPort();
	if (!s_timerPort)
		return false;

	s_timerReq = (struct TimeRequest *)CreateIORequest(s_timerPort, sizeof(struct TimeRequest));
	if (!s_timerReq) {
		DeleteMsgPort(s_timerPort);
		s_timerPort = nullptr;
		return false;
	}

	if (OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, (struct IORequest *)s_timerReq, 0) != 0) {
		DeleteIORequest((struct IORequest *)s_timerReq);
		DeleteMsgPort(s_timerPort);
		s_timerReq = nullptr;
		s_timerPort = nullptr;
		return false;
	}

	TimerBase = s_timerReq->tr_node.io_Device;
	GetSysTime(&s_startTime);

	struct EClockVal ev;
	s_eFreq = ReadEClock(&ev);
	s_eLast = ev.ev_lo;
	s_eSecs = 0;
	s_eTicks = 0;
	// ticks * 1000 has to fit 32 bits, else stay with the system time
	if (s_eFreq > 4000000UL)
		s_eFreq = 0;
	return true;
}

void timerClose() {
	if (!TimerBase)
		return;

	if (s_requestPending) {
		AbortIO((struct IORequest *)s_timerReq);
		WaitIO((struct IORequest *)s_timerReq);
		s_requestPending = false;
	}

	CloseDevice((struct IORequest *)s_timerReq);
	DeleteIORequest((struct IORequest *)s_timerReq);
	DeleteMsgPort(s_timerPort);
	s_timerReq = nullptr;
	s_timerPort = nullptr;
	TimerBase = nullptr;
}

bool timerIsOpen() {
	return TimerBase != nullptr;
}

uint32 timerMillis() {
	if (!TimerBase)
		return 0;

	if (s_eFreq) {
		// the audio process may ask for the time too
		Forbid();
		struct EClockVal ev;
		ReadEClock(&ev);
		// the low word wraps every 100 minutes, far longer than any gap
		// between two calls
		ULONG delta = ev.ev_lo - s_eLast;
		s_eLast = ev.ev_lo;
		while (delta >= s_eFreq) {
			delta -= s_eFreq;
			s_eSecs++;
		}
		s_eTicks += delta;
		if (s_eTicks >= s_eFreq) {
			s_eTicks -= s_eFreq;
			s_eSecs++;
		}
		const uint32 result = s_eSecs * 1000 + (s_eTicks * 1000) / s_eFreq;
		Permit();
		return result;
	}

	struct TimeVal now;
	GetSysTime(&now);

	uint32 secs = now.tv_secs - s_startTime.tv_secs;
	int32 micro = (int32)now.tv_micro - (int32)s_startTime.tv_micro;
	if (micro < 0) {
		micro += 1000000;
		secs--;
	}
	return secs * 1000 + (uint32)micro / 1000;
}

uint32 timerWait(uint32 msecs, uint32 extraSignals) {
	if (!TimerBase) {
		// no timer.device, just check the extra signals
		return extraSignals ? (SetSignal(0, 0) & extraSignals) : 0;
	}

	if (msecs == 0)
		return SetSignal(0, 0) & extraSignals;

	const uint32 timerSignal = 1UL << s_timerPort->mp_SigBit;

	s_timerReq->tr_node.io_Command = TR_ADDREQUEST;
	s_timerReq->tr_time.tv_secs = msecs / 1000;
	s_timerReq->tr_time.tv_micro = (msecs % 1000) * 1000;
	SetSignal(0, timerSignal);
	SendIO((struct IORequest *)s_timerReq);
	s_requestPending = true;

	const uint32 received = Wait(timerSignal | extraSignals);

	if (!CheckIO((struct IORequest *)s_timerReq))
		AbortIO((struct IORequest *)s_timerReq);
	WaitIO((struct IORequest *)s_timerReq);
	s_requestPending = false;

	const uint32 extra = received & extraSignals;
	if (extra) {
		// Wait() cleared them, set them again for whoever owns them
		SetSignal(extra, extra);
	}
	return extra;
}

} // End of namespace AmigaAGA
