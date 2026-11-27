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


#ifndef PLATFORM_AMIGAAGA_H
#define PLATFORM_AMIGAAGA_H

#include "backends/modular-backend.h"

/**
 * Native OSystem for classic AmigaOS 3.x on a 68020+ AGA Amiga
 * (A1200/A4000) without RTG, SDL or AHI.
 *
 * Single threaded and polled, like the Atari backend: timers and audio are
 * serviced from update(), which is called by pollEvent(), delayMillis() and
 * updateScreen().
 */
class OSystem_AmigaAGA final : public ModularMixerBackend, public ModularGraphicsBackend {
public:
	OSystem_AmigaAGA();
	~OSystem_AmigaAGA() override;

	void initBackend() override;
	void engineInit() override;

	Common::MutexInternal *createMutex() override;
	uint32 getMillis(bool skipRecord = false) override;
	void delayMillis(uint msecs) override;
	void getTimeAndDate(TimeDate &td, bool skipRecord = false) const override;

	Common::HardwareInputSet *getHardwareInputSet() override;

	void quit() override;
	void fatalError() override;

	void logMessage(LogMessageType::Type type, const char *message) override;
	void messageBox(LogMessageType::Type type, const char *message) override;

	void addSysArchivesToSearchSet(Common::SearchSet &s, int priority) override;
	Common::Path getDefaultConfigFileName() override;
	Common::Path getDefaultLogFileName() override;

	/** Services timers and the audio double buffer. */
	void update();

private:
	void shutdownSystem();

	bool _backendInitialized = false;
	bool _inUpdate = false;
};

/** The running OSystem (g_system cannot be downcast: virtual base). */
extern OSystem_AmigaAGA *g_amigaAGASystem;

/**
 * Backend trace, written to PROGDIR:scummvm.log when ScummVM runs with
 * --debuglevel (works in release builds, where debug() is compiled out).
 */
void amigaAGATrace(const char *format, ...) GCC_PRINTF(1, 2);

/** Logs likely return addresses found on the stack (heuristic backtrace). */
void amigaAGABacktrace(const char *label);

#endif
