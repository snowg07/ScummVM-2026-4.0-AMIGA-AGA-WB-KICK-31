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


#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "backends/mixer/amigaaga/amigaaga-mixer.h"
#include "backends/platform/amigaaga/osystem_amigaaga.h"
#include "audio/mixer_intern.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/textconsole.h"

// NDK includes last, the inline macros clash with ScummVM names
#include <exec/memory.h>
#include <exec/io.h>
#include <exec/tasks.h>
#include <devices/audio.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <graphics/gfxbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <clib/alib_protos.h>

extern struct GfxBase *GfxBase;

namespace {

const int kDefaultOutputRate = 11025;
// polled: ~370 ms per buffer at 11025 Hz, rides out slow frames
// audio process: ~46 ms. A new sound waits for the buffer playing and the
// one queued, so 46-93 ms (93-186 with 1024, 186-372 with 2048).
const int kPolledSamples = 4096;
const int kTaskSamples = 512;

const LONG kTaskPriority = 5;		// above the game (0), below input.device (20)
const ULONG kTaskStackSize = 32768;

enum {
	kCmdNone = 0,
	kCmdSuspend,
	kCmdResume,
	kCmdQuit
};

AmigaAGAMixerManager *s_audioOwner = nullptr;

const ULONG kPalClock = 3546895;
const ULONG kNtscClock = 3579545;

// allocation masks, one left (0/3) + one right (1/2)
UBYTE s_allocationMap[] = { 0x03, 0x05, 0x0A, 0x0C };

inline struct IOAudio *ioa(void *p) { return (struct IOAudio *)p; }

// NP_Entry gets no arguments, hence the global
void audioProcessEntry() {
	if (s_audioOwner)
		s_audioOwner->runAudioProcess();
}

} // End of anonymous namespace

AmigaAGAMixerManager::AmigaAGAMixerManager() : MixerManager() {
	memset(_writeRequests, 0, sizeof(_writeRequests));

	ConfMan.registerDefault("output_rate", kDefaultOutputRate);
	_outputRate = ConfMan.getInt("output_rate");
	if (_outputRate <= 0)
		_outputRate = kDefaultOutputRate;

	ConfMan.registerDefault("amiga_audio_task", true);
	_useTask = ConfMan.getBool("amiga_audio_task");

	const int defaultSamples = _useTask ? kTaskSamples : kPolledSamples;
	ConfMan.registerDefault("audio_buffer_size", defaultSamples);
	_samples = ConfMan.getInt("audio_buffer_size");
	if (_samples < 256)
		_samples = defaultSamples;
	_samples &= ~1;	// audio.device wants an even length
}

AmigaAGAMixerManager::~AmigaAGAMixerManager() {
	if (_useTask) {
		// the process closes the device itself and exits
		if (_processTask)
			sendCommand(kCmdQuit);
		_processTask = nullptr;
		if (_ackSignal >= 0)
			FreeSignal(_ackSignal);
		_ackSignal = -1;
		s_audioOwner = nullptr;
	} else {
		closeAudio();
	}
	// ~MixerManager deletes the mixer, the process is gone by then
	delete[] _mixBuffer;
	_mixBuffer = nullptr;
}

void AmigaAGAMixerManager::init() {
	const ULONG clock = (GfxBase && (GfxBase->DisplayFlags & PAL)) ? kPalClock : kNtscClock;
	ULONG period = clock / _outputRate;
	if (period < 124) {
		// Paula DMA limit (~28.6 kHz). The mixer has to render at that rate
		// too, or output_rate=44100 plays at two thirds of the speed.
		period = 124;
		_outputRate = clock / period;
	}
	if (period > 65535)
		period = 65535;
	_period = (uint16)period;
	// mixer keeps the nominal rate. Paula really plays clock / period (11049
	// for 11025 on PAL, +0.2%, can't hear it), but with equal rates the mixer
	// copies 11025 Hz sounds instead of resampling, which cost ~14% CPU.

	_mixBuffer = new int32[_samples];

	// mono, 32 bit unclamped, mixInto() clamps to 8 bit
	_mixer = new Audio::MixerImpl(_outputRate, false, _samples, 4, false);

	if (_useTask && !startAudioProcess()) {
		amigaAGATrace("audio: cannot start the audio process, polled mode");
		_useTask = false;
	}
	if (!_useTask && !openAudio()) {
		warning("Cannot allocate the audio channels: sound disabled");
		closeAudio();
	}
	amigaAGATrace("audio: device %d, %s, %d Hz, period %u, %d samples, channels L=%lx R=%lx", _deviceOpen,
				  _useTask ? "audio process" : "polled", _outputRate, _period, _samples,
				  (unsigned long)_channelMask[0], (unsigned long)_channelMask[1]);

	debug(1, "AmigaAGAMixerManager: %d Hz, %d samples per buffer, period %u", _outputRate, _samples, _period);

	_mixer->setReady(_deviceOpen);

	if (_deviceOpen) {
		if (_useTask)
			sendCommand(kCmdResume);
		else
			startPlayback();
	}
}

bool AmigaAGAMixerManager::startAudioProcess() {
	_mainTask = FindTask(nullptr);
	_ackSignal = AllocSignal(-1);
	if (_ackSignal < 0)
		return false;
	SetSignal(0, 1UL << _ackSignal);

	s_audioOwner = this;
	_processReady = false;
	struct Process *proc = CreateNewProcTags(
		NP_Entry, (ULONG)audioProcessEntry,
		NP_Name, (ULONG)"ScummVM audio",
		NP_Priority, kTaskPriority,
		NP_StackSize, kTaskStackSize,
		TAG_DONE);
	if (!proc) {
		FreeSignal(_ackSignal);
		_ackSignal = -1;
		s_audioOwner = nullptr;
		return false;
	}

	// process opens audio.device and signals back either way
	Wait(1UL << _ackSignal);
	if (!_processReady) {
		// failed, already gone
		FreeSignal(_ackSignal);
		_ackSignal = -1;
		s_audioOwner = nullptr;
		return false;
	}
	_processTask = &proc->pr_Task;
	return true;
}

void AmigaAGAMixerManager::sendCommand(int command) {
	_command = command;
	Signal((struct Task *)_processTask, 1UL << _ctrlSignal);
	Wait(1UL << _ackSignal);
}

void AmigaAGAMixerManager::runAudioProcess() {
	struct Task *mainTask = (struct Task *)_mainTask;
	const ULONG ack = 1UL << _ackSignal;

	_ctrlSignal = AllocSignal(-1);
	if (_ctrlSignal < 0 || !openAudio()) {
		closeAudio();
		if (_ctrlSignal >= 0)
			FreeSignal(_ctrlSignal);
		_ctrlSignal = -1;
		// Forbid() so the main task can't go on and unload this code before
		// the process is really gone, RemTask() on exit breaks it
		Forbid();
		_processReady = false;
		Signal(mainTask, ack);
		return;
	}

	_processReady = true;
	Signal(mainTask, ack);

	const ULONG ctrl = 1UL << _ctrlSignal;

	// an error() inside mixCallback() comes back here, see fatalError():
	// stop the sound and wait for the main task's quit command
	jmp_buf fatal;
	if (setjmp(fatal))
		stopPlayback();
	g_amigaAudioFatalJmp = &fatal;

	for (;;) {
		const ULONG received = Wait(_signalMask | ctrl);

		if (received & ctrl) {
			const int command = _command;
			_command = kCmdNone;
			if (command == kCmdQuit)
				break;
			if (command == kCmdSuspend)
				stopPlayback();
			else if (command == kCmdResume)
				startPlayback();
			Signal(mainTask, ack);
		}

		if (received & _signalMask)
			refill();
	}

	g_amigaAudioFatalJmp = nullptr;
	stopPlayback();
	closeAudio();
	FreeSignal(_ctrlSignal);
	_ctrlSignal = -1;

	Forbid();
	Signal(mainTask, ack);
}

bool AmigaAGAMixerManager::openAudio() {
	struct MsgPort *port = CreateMsgPort();
	if (!port)
		return false;
	_port = port;
	_signalMask = 1UL << port->mp_SigBit;

	struct IOAudio *req = (struct IOAudio *)CreateIORequest(port, sizeof(struct IOAudio));
	if (!req)
		return false;
	_allocRequest = req;

	req->ioa_Request.io_Message.mn_Node.ln_Pri = 127;	// don't let others steal the channels
	req->ioa_Request.io_Flags = ADIOF_NOWAIT;
	req->ioa_AllocKey = 0;
	req->ioa_Data = s_allocationMap;
	req->ioa_Length = sizeof(s_allocationMap);

	if (OpenDevice((CONST_STRPTR)AUDIONAME, 0, (struct IORequest *)req, 0) != 0)
		return false;
	_deviceOpen = true;

	const uint32 allocated = (uint32)req->ioa_Request.io_Unit;
	_channelMask[0] = allocated & 0x09;	// left: 0 or 3
	_channelMask[1] = allocated & 0x06;	// right: 1 or 2
	if (!_channelMask[0] || !_channelMask[1])
		return false;

	for (int b = 0; b < 2; ++b) {
		_chipBuffers[b] = (int8 *)AllocVec(_samples, MEMF_CHIP | MEMF_CLEAR);
		if (!_chipBuffers[b])
			return false;
	}

	for (int ch = 0; ch < 2; ++ch) {
		for (int b = 0; b < 2; ++b) {
			struct IOAudio *w = (struct IOAudio *)AllocVec(sizeof(struct IOAudio), MEMF_PUBLIC | MEMF_CLEAR);
			if (!w)
				return false;
			CopyMem(req, w, sizeof(struct IOAudio));
			w->ioa_Request.io_Message.mn_ReplyPort = port;
			w->ioa_Request.io_Unit = (struct Unit *)_channelMask[ch];
			w->ioa_Request.io_Command = CMD_WRITE;
			w->ioa_Request.io_Flags = ADIOF_PERVOL;
			w->ioa_Data = (UBYTE *)_chipBuffers[b];
			w->ioa_Length = _samples;
			w->ioa_Period = _period;
			w->ioa_Volume = 64;
			w->ioa_Cycles = 1;
			_writeRequests[ch][b] = w;
		}
	}

	return true;
}

void AmigaAGAMixerManager::closeAudio() {
	stopPlayback();

	for (int ch = 0; ch < 2; ++ch) {
		for (int b = 0; b < 2; ++b) {
			if (_writeRequests[ch][b]) {
				FreeVec(_writeRequests[ch][b]);
				_writeRequests[ch][b] = nullptr;
			}
		}
	}

	if (_deviceOpen) {
		CloseDevice((struct IORequest *)_allocRequest);	// also frees the channels
		_deviceOpen = false;
	}
	if (_allocRequest) {
		DeleteIORequest((struct IORequest *)_allocRequest);
		_allocRequest = nullptr;
	}
	for (int b = 0; b < 2; ++b) {
		if (_chipBuffers[b]) {
			FreeVec(_chipBuffers[b]);
			_chipBuffers[b] = nullptr;
		}
	}
	if (_port) {
		DeleteMsgPort((struct MsgPort *)_port);
		_port = nullptr;
	}
	_signalMask = 0;
}

void AmigaAGAMixerManager::mixInto(int8 *dst) {
	const int processed = _mixer->mixCallback((byte *)_mixBuffer, _samples * 4);

	// chip RAM is slow with 8 planes of AGA DMA going, so write longs (4
	// samples). Clipping is rare, one compare per sample.
	const int32 *src = _mixBuffer;
	uint32 *dst32 = (uint32 *)dst;	// AllocVec(): long aligned
	int i = 0;
	uint32 any = 0;
	for (; i + 4 <= processed; i += 4) {
		uint32 packed = 0;
		for (int k = 0; k < 4; ++k) {
			int32 v = src[i + k] >> 8;
			if ((uint32)(v + 128) > 255)
				v = (v < 0) ? -128 : 127;
			packed = (packed << 8) | (uint8)v;
		}
		*dst32++ = packed;
		any |= packed;
	}
	for (; i < processed; ++i) {
		int32 v = src[i] >> 8;
		if ((uint32)(v + 128) > 255)
			v = (v < 0) ? -128 : 127;
		dst[i] = (int8)v;
		any |= (uint8)v;
	}
	if (any)
		_audible++;
	if (processed < _samples)
		memset(dst + processed, 0, _samples - processed);
}

void AmigaAGAMixerManager::queueBuffer(int index) {
	BeginIO((struct IORequest *)_writeRequests[0][index]);
	BeginIO((struct IORequest *)_writeRequests[1][index]);
}

void AmigaAGAMixerManager::startPlayback() {
	if (!_deviceOpen || _playing || _audioSuspended)
		return;

	struct IOAudio *ctrl = ioa(_allocRequest);

	// CMD_STOP first so both channels start in sync on CMD_START
	ctrl->ioa_Request.io_Command = CMD_STOP;
	ctrl->ioa_Request.io_Unit = (struct Unit *)(_channelMask[0] | _channelMask[1]);
	ctrl->ioa_Request.io_Flags = IOF_QUICK;
	DoIO((struct IORequest *)ctrl);

	mixInto(_chipBuffers[0]);
	mixInto(_chipBuffers[1]);
	queueBuffer(0);
	queueBuffer(1);

	ctrl->ioa_Request.io_Command = CMD_START;
	ctrl->ioa_Request.io_Unit = (struct Unit *)(_channelMask[0] | _channelMask[1]);
	ctrl->ioa_Request.io_Flags = IOF_QUICK;
	DoIO((struct IORequest *)ctrl);

	_nextBuffer = 0;
	_playing = true;
}

void AmigaAGAMixerManager::stopPlayback() {
	if (!_playing)
		return;

	for (int ch = 0; ch < 2; ++ch) {
		for (int b = 0; b < 2; ++b) {
			struct IORequest *r = (struct IORequest *)_writeRequests[ch][b];
			if (!CheckIO(r))
				AbortIO(r);
			WaitIO(r);
		}
	}
	_playing = false;
}

void AmigaAGAMixerManager::update() {
	if (_useTask) {
		// the process feeds Paula, just trace its counters
		if (_underruns != _tracedUnderruns) {
			_tracedUnderruns = _underruns;
			amigaAGATrace("audio: underrun #%u, restarted", (unsigned)_tracedUnderruns);
		}
		if (_refills / 100 != _tracedRefills / 100) {
			_tracedRefills = _refills;
			amigaAGATrace("audio: %u buffers refilled, %u with sound", (unsigned)_tracedRefills, (unsigned)_audible);
		}
		return;
	}
	refill();
}

void AmigaAGAMixerManager::refill() {
	if (!_playing || _audioSuspended)
		return;

	// every buffer done on both channels, oldest first
	for (int n = 0; n < 2; ++n) {
		const int b = _nextBuffer;
		struct IORequest *left = (struct IORequest *)_writeRequests[0][b];
		struct IORequest *right = (struct IORequest *)_writeRequests[1][b];
		if (!CheckIO(left) || !CheckIO(right))
			break;
		WaitIO(left);
		WaitIO(right);

		const int other = b ^ 1;
		const bool starved = CheckIO((struct IORequest *)_writeRequests[0][other]) != nullptr;
		if (starved) {
			// both ran dry, restart in sync
			WaitIO((struct IORequest *)_writeRequests[0][other]);
			WaitIO((struct IORequest *)_writeRequests[1][other]);
			_playing = false;
			_underruns++;
			if (!_useTask)
				amigaAGATrace("audio: underrun #%u, restarting", (unsigned)_underruns);
			startPlayback();
			return;
		}

		mixInto(_chipBuffers[b]);
		queueBuffer(b);
		_nextBuffer = other;

		_refills++;
		if (!_useTask && (_refills % 50) == 0)
			amigaAGATrace("audio: %u buffers refilled, %u with sound", (unsigned)_refills, (unsigned)_audible);
	}
}

void AmigaAGAMixerManager::suspendAudio() {
	if (_audioSuspended)
		return;
	if (_useTask) {
		if (_processTask)
			sendCommand(kCmdSuspend);
	} else {
		stopPlayback();
	}
	_audioSuspended = true;
}

int AmigaAGAMixerManager::resumeAudio() {
	if (!_audioSuspended)
		return -2;
	_audioSuspended = false;
	if (_useTask) {
		if (_processTask)
			sendCommand(kCmdResume);
	} else {
		startPlayback();
	}
	return 0;
}
