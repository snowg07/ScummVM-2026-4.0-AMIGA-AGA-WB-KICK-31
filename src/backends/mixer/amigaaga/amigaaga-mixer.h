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


#ifndef BACKENDS_MIXER_AMIGAAGA_H
#define BACKENDS_MIXER_AMIGAAGA_H

#include "backends/mixer/mixer.h"

/**
 * Paula output through audio.device, without AHI.
 *
 * ScummVM's mixer runs in mono; the same 8-bit buffer is played on one left
 * and one right channel (centred sound). Two buffers in chip RAM are queued
 * on each channel.
 *
 * Normally a separate DOS process ("ScummVM audio", priority +5) owns
 * audio.device and refills each buffer as soon as it finishes playing, so
 * the sound keeps going while the game spends a long time drawing. If that
 * process cannot be started (or amiga_audio_task=false), update(), called
 * from the OSystem polling points, refills the buffers instead.
 */
class AmigaAGAMixerManager : public MixerManager {
public:
	AmigaAGAMixerManager();
	~AmigaAGAMixerManager() override;

	void init() override;
	void update();

	void suspendAudio() override;
	int resumeAudio() override;

	/** Signal(s) set when a buffer finishes playing (polled mode only, to wake up waits). */
	uint32 getSignalMask() const { return _useTask ? 0 : _signalMask; }

	/** Body of the audio process (internal). */
	void runAudioProcess();

private:
	bool openAudio();
	void closeAudio();
	void startPlayback();
	void stopPlayback();
	void refill();
	void mixInto(int8 *dst);
	void queueBuffer(int index);

	bool startAudioProcess();
	void sendCommand(int command);

	void *_port = nullptr;				// struct MsgPort *
	void *_allocRequest = nullptr;		// struct IOAudio * used to open the device
	void *_writeRequests[2][2];			// [channel L/R][buffer] struct IOAudio *
	int8 *_chipBuffers[2] = { nullptr, nullptr };
	uint32 _channelMask[2] = { 0, 0 };	// left, right
	bool _deviceOpen = false;
	bool _playing = false;
	int _nextBuffer = 0;
	uint32 _signalMask = 0;

	// Audio process
	bool _useTask = false;
	void *_mainTask = nullptr;			// struct Task *
	void *_processTask = nullptr;		// struct Task * of the audio process
	int _ackSignal = -1;				// main task signal: command done
	int _ctrlSignal = -1;				// audio process signal: command pending
	volatile int _command = 0;
	volatile bool _processReady = false;
	// Counters written by the audio process, traced by update() in the main task
	volatile uint32 _underruns = 0;
	volatile uint32 _refills = 0;
	volatile uint32 _audible = 0;	// buffers that were not silent (for the trace)
	uint32 _tracedUnderruns = 0;
	uint32 _tracedRefills = 0;

	int _outputRate = 0;
	int _samples = 0;
	uint16 _period = 0;
	int32 *_mixBuffer = nullptr;
};

#endif
