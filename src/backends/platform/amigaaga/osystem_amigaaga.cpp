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

#include "common/scummsys.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <exception>
#include <setjmp.h>

#include "backends/platform/amigaaga/osystem_amigaaga.h"
#include "backends/platform/amigaaga/amigaaga-timer.h"
#include "backends/platform/amigaaga/amigaaga-profiler.h"
#include "backends/platform/amigaaga/amigaaga-mathfix.h"
#include "backends/platform/amigaaga/amigaaga-gamedefaults.h"
#include "backends/events/amigaaga/amigaaga-events.h"
#include "backends/events/default/default-events.h"
#include "backends/fs/amigaos3/amigaos3-fs-factory.h"
#include "backends/graphics/amigaaga/amigaaga-graphics.h"
#include "backends/keymapper/hardware-input.h"
#include "backends/mixer/amigaaga/amigaaga-mixer.h"
#include "backends/saves/default/default-saves.h"
#include "backends/timer/default/default-timer.h"
#include "base/main.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/fs.h"
#include "common/textconsole.h"
#include "gui/ThemeEngine.h"

// NDK headers last, their inlines are function-like macros
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/semaphores.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <graphics/gfxbase.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
// icon.library only for the Play icon's tool types: own base, opened and
// closed around the lookup
static struct Library *s_iconBase = nullptr;
#define ICON_BASE_NAME s_iconBase
#include <proto/icon.h>

// opened by hand in initBackend(), not by libnix at startup, so --version,
// --list-engines, --detect etc. still run without graphics (amitools' vamos)
struct GfxBase *GfxBase = nullptr;
struct IntuitionBase *IntuitionBase = nullptr;

// for libnix's stack swap (-Wl,-u,___stkswap), the engines need way more
// than the 4 KB default
unsigned long __stack = 384 * 1024;

extern struct ExecBase *SysBase;

// backends/midi/camd.cpp
void amigaAGACamdAllNotesOff();

namespace {

const char *const kConfigFile = "PROGDIR:scummvm.ini";
const char *const kLogFile = "PROGDIR:scummvm.log";
const char *const kSavePath = "PROGDIR:saves";

char s_lastErrorMessage[512] = { 0 };
FILE *s_logFile = nullptr;

// All mutexes are kept in a list, so that the audio process can let go of
// the ones it holds when an error stops it in the middle of the mixing
// (releaseMutexesOfThisTask()).
class AmigaSemaphoreMutex final : public Common::MutexInternal {
public:
	AmigaSemaphoreMutex() {
		memset(&_semaphore, 0, sizeof(_semaphore));
		InitSemaphore(&_semaphore);
		Forbid();
		_next = s_first;
		s_first = this;
		Permit();
	}

	~AmigaSemaphoreMutex() override {
		Forbid();
		for (AmigaSemaphoreMutex **p = &s_first; *p; p = &(*p)->_next) {
			if (*p == this) {
				*p = _next;
				break;
			}
		}
		Permit();
	}

	static void releaseMutexesOfThisTask() {
		struct Task *me = FindTask(nullptr);
		Forbid();
		for (AmigaSemaphoreMutex *m = s_first; m; m = m->_next) {
			while (m->_semaphore.ss_Owner == me)
				ReleaseSemaphore(&m->_semaphore);
		}
		Permit();
	}

	bool lock() override {
		ObtainSemaphore(&_semaphore);
		return true;
	}

	bool unlock() override {
		ReleaseSemaphore(&_semaphore);
		return true;
	}

private:
	struct SignalSemaphore _semaphore;
	AmigaSemaphoreMutex *_next = nullptr;
	static AmigaSemaphoreMutex *s_first;
};

AmigaSemaphoreMutex *AmigaSemaphoreMutex::s_first = nullptr;

// an error() in the audio process, waiting for the main task to act on it
volatile bool s_audioFatal = false;

void closeLibraries() {
	if (IntuitionBase) {
		CloseLibrary((struct Library *)IntuitionBase);
		IntuitionBase = nullptr;
	}
	if (GfxBase) {
		CloseLibrary((struct Library *)GfxBase);
		GfxBase = nullptr;
	}
}

void showRequester(const char *title, const char *message) {
	// an error before the libraries are open, or after they were closed for
	// it: Intuition just for the requester
	const bool ownIntuition = !IntuitionBase;
	if (ownIntuition)
		IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 36);
	if (!IntuitionBase)
		return;

	struct EasyStruct es;
	es.es_StructSize = sizeof(es);
	es.es_Flags = 0;
	es.es_Title = (CONST_STRPTR)title;
	es.es_TextFormat = (CONST_STRPTR)"%s";
	es.es_GadgetFormat = (CONST_STRPTR)"OK";

	struct Window *window = nullptr;
	if (g_amigaAGASystem) {
		AmigaAGAGraphicsManager *gfx = dynamic_cast<AmigaAGAGraphicsManager *>(
			g_amigaAGASystem->getGraphicsManager());
		if (gfx)
			window = (struct Window *)gfx->getWindow();
	}

	EasyRequest(window, &es, nullptr, (ULONG)message);

	if (ownIntuition) {
		CloseLibrary((struct Library *)IntuitionBase);
		IntuitionBase = nullptr;
	}
}

} // End of anonymous namespace

OSystem_AmigaAGA *g_amigaAGASystem = nullptr;
jmp_buf *g_amigaAudioFatalJmp = nullptr;

int main(int argc, char *argv[]);

void amigaAGABacktrace(const char *label) {
	if (gDebugLevel <= 0)
		return;

	// anything in our hunk right after a JSR/BSR. &main is logged too, to map
	// them on the host the way profile.py does
	const uint32 codeStart = (uint32)(void *)&main - 0x40000;
	const uint32 codeEnd = (uint32)(void *)&main + 0x600000;
	char buffer[256];
	int len = snprintf(buffer, sizeof(buffer), "backtrace %s (main %p):", label, (void *)&main);
	const uint32 *sp = (const uint32 *)__builtin_frame_address(0);
	for (int i = 0, found = 0; i < 1024 && found < 12 && len < (int)sizeof(buffer) - 12; ++i) {
		const uint32 v = sp[i];
		if ((v & 1) || v < codeStart || v >= codeEnd)
			continue;
		const uint16 *ins = (const uint16 *)v;
		// jsr (an), jsr abs.l, bsr.w, bsr.l, jsr d16(an)
		const bool afterJsr = (ins[-1] & 0xFFC0) == 0x4E80 || (ins[-3] & 0xFFFF) == 0x4EB9 ||
							  (ins[-2] & 0xFF00) == 0x6100 || (ins[-3] & 0xFFFF) == 0x61FF || (ins[-2] & 0xFFF8) == 0x4EA8;
		if (!afterJsr)
			continue;
		len += snprintf(buffer + len, sizeof(buffer) - len, " %lx", (unsigned long)v);
		found++;
	}
	amigaAGATrace("%s", buffer);
}

// libnix stdio isn't reentrant, only the main task logs. The audio process
// just counts, update() traces that.
static struct Task *s_mainTask = nullptr;

static bool isMainTask() {
	return !s_mainTask || FindTask(nullptr) == s_mainTask;
}

void amigaAGATrace(const char *format, ...) {
	if (gDebugLevel <= 0 || !isMainTask())
		return;

	char buffer[256];
	va_list va;
	va_start(va, format);
	vsnprintf(buffer, sizeof(buffer), format, va);
	va_end(va);

	FILE *f = fopen(kLogFile, "a");
	if (f) {
		fprintf(f, "[%u s%u] AGA: %s\n", (unsigned)AmigaAGA::timerMillis(),
				(unsigned)AmigaAGA::profilerSampleCount(), buffer);
		fclose(f);
	}
}

// libnix calls this in its file functions and by itself ends the program on
// Ctrl-C, without our shutdown: the screen stayed open and the audio process
// went on in unloaded code (a crash at the next start). With the screen open
// Ctrl-C is left for AmigaAGAEventSource, which makes a normal quit of it.
extern "C" void __chkabort(void) {
	if (g_amigaAGASystem && g_amigaAGASystem->getGraphicsManager())
		return;
	if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C)
		exit(20);
}

OSystem_AmigaAGA::OSystem_AmigaAGA() {
	g_amigaAGASystem = this;
	_fsFactory = new AmigaOS3FilesystemFactory();
}

OSystem_AmigaAGA::~OSystem_AmigaAGA() {
	shutdownSystem();
	g_amigaAGASystem = nullptr;
}

void OSystem_AmigaAGA::shutdownSystem() {
	// audio first (chip buffers, channels), then the screen. The OS frees
	// none of it on exit.
	delete _mixerManager;
	_mixerManager = nullptr;

	delete _graphicsManager;
	_graphicsManager = nullptr;

	AmigaAGA::profilerStop();

	if (_backendInitialized) {
		AmigaAGA::timerClose();
		closeLibraries();
		_backendInitialized = false;
	}

	if (s_logFile) {
		fclose(s_logFile);
		s_logFile = nullptr;
	}
}

void OSystem_AmigaAGA::initBackend() {
	if (!(SysBase->AttnFlags & AFF_68020))
		error("ScummVM AGA needs a 68020 or better CPU");

	// load address, to map PCs from the emulator debugger or profiles to symbols
	amigaAGATrace("main() at %p, main task %p", (void *)&main, (void *)s_mainTask);

	// debuglevel >= 4: PC sampler on (tools/profile.py)
	if (gDebugLevel >= 4) {
		AmigaAGA::profilerStart();
		// exec jump table (4EF9 = jmp abs.l), lets profile.py --lvo name ROM samples
		const UWORD negSize = ((struct Library *)SysBase)->lib_NegSize;
		for (int lvo = 30; lvo <= negSize - 6; lvo += 6) {
			const UBYTE *entry = (const UBYTE *)SysBase - lvo;
			if (entry[0] == 0x4E && entry[1] == 0xF9)
				amigaAGATrace("LVO exec -%d %08lx", lvo, (unsigned long)*(const ULONG *)(entry + 2));
		}
	}

	GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
	IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
	if (!GfxBase || !IntuitionBase) {
		closeLibraries();
		error("ScummVM AGA needs AmigaOS 3.0 (V39) or better");
	}

	// SetPatch normally turns AGA on. Booted from a minimal disk without it,
	// do it here.
	if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) {
		const ULONG before = GfxBase->ChipRevBits0;
		SetChipRev(SETCHIPREV_BEST);
		amigaAGATrace("SetChipRev: %02lx -> %02x", (unsigned long)before, (unsigned)GfxBase->ChipRevBits0);
	}
	// just an early warning, the graphics manager reports the real failure
	if (!(GfxBase->ChipRevBits0 & (GFXF_AA_ALICE | GFXF_AA_LISA)))
		warning("AGA chipset not detected: the 256 colour screen will probably fail to open");

	if (!AmigaAGA::timerOpen()) {
		closeLibraries();
		error("Cannot open timer.device");
	}

	_backendInitialized = true;
	amigaAGATrace("initBackend: CPU flags %04x, chip rev %02x, fast %lu KB, chip %lu KB",
				  (unsigned)SysBase->AttnFlags, (unsigned)GfxBase->ChipRevBits0,
				  (unsigned long)(AvailMem(MEMF_FAST) >> 10), (unsigned long)(AvailMem(MEMF_CHIP) >> 10));

	// 14 MHz 68020 defaults: no OPL emulation, no autosave (long pauses).
	// Explicitly in the app domain: with --auto-detect the game domain is
	// already active, and a value there would look like the user's own
	// choice to amigaaga-gamedefaults.cpp.
	const Common::String app = Common::ConfigManager::kApplicationDomain;
	if (!ConfMan.hasKey("opl_driver", app))
		ConfMan.set("opl_driver", "null", app);
	if (!ConfMan.hasKey("music_driver", app))
		ConfMan.set("music_driver", "null", app);
	if (!ConfMan.hasKey("autosave_period", app))
		ConfMan.setInt("autosave_period", 0, app);
	// builtin theme, standard renderer, no BDF font scaling. The scaling is
	// float maths, with soft-float the first theme load took ~90 s.
	if (!ConfMan.hasKey("gui_theme"))
		ConfMan.set("gui_theme", "builtin");
	if (!ConfMan.hasKey("gui_renderer"))
		ConfMan.set("gui_renderer", GUI::ThemeEngine::findModeConfigName(GUI::ThemeEngine::kGfxStandard));
	ConfMan.registerDefault("gui_disable_fixed_font_scaling", true);

	// SCUMM v7 (FT, The Dig) would cache up to 6 MB. Take a quarter of the
	// free memory, 600 KB..6 MB, amiga_resource_cache=<KB> overrides.
	{
		const uint32 freeKB = (uint32)(AvailMem(MEMF_ANY) >> 10);
		ConfMan.registerDefault("amiga_resource_cache", (int)CLIP<uint32>(freeKB / 4, 600, 6144));
		amigaAGATrace("memory: %lu KB free (fast %lu KB, chip %lu KB), resource cache %d KB",
					  (unsigned long)freeKB, (unsigned long)(AvailMem(MEMF_FAST) >> 10),
					  (unsigned long)(AvailMem(MEMF_CHIP) >> 10), ConfMan.getInt("amiga_resource_cache"));
	}

	_timerManager = new DefaultTimerManager();
	_savefileManager = new DefaultSaveFileManager(Common::Path(kSavePath));

	AmigaAGAEventSource *eventSource = new AmigaAGAEventSource();
	_eventManager = new DefaultEventManager(makeKeyboardRepeatingEventSource(eventSource));

	amigaAGATrace("opening the screen");
	AmigaAGAGraphicsManager *graphicsManager = new AmigaAGAGraphicsManager();
	amigaAGATrace("screen open");
	_graphicsManager = graphicsManager;
	eventSource->setGraphicsManager(graphicsManager);

	AmigaAGAMixerManager *mixerManager = new AmigaAGAMixerManager();
	_mixerManager = mixerManager;
	mixerManager->init();
	amigaAGATrace("audio ready");

	BaseBackend::initBackend();
	amigaAGATrace("initBackend done");
}

Common::MutexInternal *OSystem_AmigaAGA::createMutex() {
	return new AmigaSemaphoreMutex();
}

uint32 OSystem_AmigaAGA::getMillis(bool skipRecord) {
	return AmigaAGA::timerMillis();
}

void OSystem_AmigaAGA::delayMillis(uint msecs) {
	static uint32 s_calls = 0;
	if (++s_calls <= 3 || (s_calls % 200) == 0)
		amigaAGATrace("delayMillis #%u (%u ms)", (unsigned)s_calls, msecs);
	if (!AmigaAGA::timerIsOpen()) {
		Delay((msecs + 19) / 20);
		return;
	}

	const uint32 start = getMillis();
	const uint32 audioSignals = _mixerManager ? ((AmigaAGAMixerManager *)_mixerManager)->getSignalMask() : 0;

	for (;;) {
		update();

		const uint32 elapsed = getMillis() - start;
		if (elapsed >= msecs)
			break;

		// short slices so polled audio gets refilled in time
		AmigaAGA::timerWait(MIN<uint32>(msecs - elapsed, 10), audioSignals);
	}
}

void OSystem_AmigaAGA::getTimeAndDate(TimeDate &td, bool skipRecord) const {
	time_t curTime = time(nullptr);
	struct tm t = *localtime(&curTime);
	td.tm_sec = t.tm_sec;
	td.tm_min = t.tm_min;
	td.tm_hour = t.tm_hour;
	td.tm_mday = t.tm_mday;
	td.tm_mon = t.tm_mon;
	td.tm_year = t.tm_year;
	td.tm_wday = t.tm_wday;
}

Common::HardwareInputSet *OSystem_AmigaAGA::getHardwareInputSet() {
	Common::CompositeHardwareInputSet *inputSet = new Common::CompositeHardwareInputSet();
	inputSet->addHardwareInputSet(new Common::MouseHardwareInputSet(Common::defaultMouseButtons));
	inputSet->addHardwareInputSet(new Common::KeyboardHardwareInputSet(Common::defaultKeys, Common::defaultModifiers));
	return inputSet;
}

void OSystem_AmigaAGA::engineInit() {
	// music device etc., see amigaaga-gamedefaults.cpp
	AmigaAGA::applyGameDefaults();
}

void OSystem_AmigaAGA::quit() {
	destroy();
	exit(0);
}

void OSystem_AmigaAGA::fatalError() {
	// error() or out of memory inside the audio process (a decoder in
	// mixCallback()). Shutting down from there would wait for an answer
	// from itself, with the mixer's mutex held. Let go of the mutexes, jump
	// back into the process's own loop, and have the main task do the
	// shutdown at its next update().
	if (!isMainTask() && g_amigaAudioFatalJmp) {
		s_audioFatal = true;
		AmigaSemaphoreMutex::releaseMutexesOfThisTask();
		longjmp(*g_amigaAudioFatalJmp, 1);
	}

	// screen has to go first, or the requester ends up behind it
	delete _mixerManager;
	_mixerManager = nullptr;
	delete _graphicsManager;
	_graphicsManager = nullptr;

	// a MIDI device on CAMD keeps sounding its notes while the requester
	// is open; the driver itself is closed by its exit handler
	amigaAGACamdAllNotesOff();
	if (s_lastErrorMessage[0])
		showRequester("ScummVM", s_lastErrorMessage);

	destroy();
	exit(1);
}

void OSystem_AmigaAGA::logMessage(LogMessageType::Type type, const char *message) {
	if (type == LogMessageType::kError)
		snprintf(s_lastErrorMessage, sizeof(s_lastErrorMessage), "%s", message);

	// libnix stdio isn't reentrant, see amigaAGATrace()
	if (!isMainTask())
		return;

	// --debuglevel: append + close every time, survives a crash
	if (gDebugLevel > 0 && isMainTask()) {
		FILE *f = fopen(kLogFile, "a");
		if (f) {
			fprintf(f, "[%u] %s", (unsigned)AmigaAGA::timerMillis(), message);
			fclose(f);
		}
	}

	if (Cli()) {
		FILE *output = (type == LogMessageType::kInfo || type == LogMessageType::kDebug) ? stdout : stderr;
		fputs(message, output);
		fflush(output);
		return;
	}

	// from Workbench, no console
	if (!s_logFile)
		s_logFile = fopen(kLogFile, "w");
	if (s_logFile) {
		fputs(message, s_logFile);
		fflush(s_logFile);
	}
}

void OSystem_AmigaAGA::messageBox(LogMessageType::Type type, const char *message) {
	// error() calls fatalError() next, which closes the game screen and
	// shows the message on the Workbench. A requester opened here would wait
	// for its answer with the game screen still up.
	if (type == LogMessageType::kError)
		return;
	showRequester("ScummVM", message);
}

void OSystem_AmigaAGA::addSysArchivesToSearchSet(Common::SearchSet &s, int priority) {
	Common::FSNode dataNode(Common::Path("PROGDIR:data"));
	if (dataNode.exists() && dataNode.isDirectory() && dataNode.isReadable())
		s.addDirectory(dataNode, priority);

	Common::FSNode progNode(Common::Path("PROGDIR:"));
	if (progNode.exists())
		s.addDirectory(progNode, priority - 1);
}

Common::Path OSystem_AmigaAGA::getDefaultConfigFileName() {
	return Common::Path(kConfigFile);
}

Common::Path OSystem_AmigaAGA::getDefaultLogFileName() {
	return Common::Path();
}

void OSystem_AmigaAGA::update() {
	if (s_audioFatal) {
		s_audioFatal = false;
		fatalError();	// does not return
	}

	// timer callbacks can call delayMillis()/pollEvent(), don't re-enter
	if (_inUpdate)
		return;
	_inUpdate = true;

	// profiler flush every ~2 s
	static uint32 s_lastFlush = 0;
	const uint32 now = getMillis();

	// long gaps here starve polled audio, log them
	static uint32 s_lastUpdate = 0;
	if (s_lastUpdate && now - s_lastUpdate > 150)
		amigaAGATrace("update gap %u ms", (unsigned)(now - s_lastUpdate));
	s_lastUpdate = now;
	if (now - s_lastFlush > 2000) {
		s_lastFlush = now;
		AmigaAGA::profilerFlush();
	}

	static uint32 s_lastMemTrace = 0;
	if (gDebugLevel > 0 && now - s_lastMemTrace > 10000) {
		s_lastMemTrace = now;
		amigaAGATrace("memory: fast %lu KB (largest %lu), chip %lu KB",
					  (unsigned long)(AvailMem(MEMF_FAST) >> 10),
					  (unsigned long)(AvailMem(MEMF_FAST | MEMF_LARGEST) >> 10),
					  (unsigned long)(AvailMem(MEMF_CHIP) >> 10));
	}

	if (_timerManager)
		((DefaultTimerManager *)_timerManager)->checkTimers();
	if (_mixerManager)
		((AmigaAGAMixerManager *)_mixerManager)->update();

	_inUpdate = false;
}

// pr_WindowPtr as it was at start: error() and quit() leave through exit(),
// and from a Shell the process is the Shell's own
static struct Process *s_windowPtrProcess = nullptr;
static APTR s_oldWindowPtr = nullptr;

static void restoreWindowPtrAtExit() {
	if (s_windowPtrProcess)
		s_windowPtrProcess->pr_WindowPtr = s_oldWindowPtr;
	s_windowPtrProcess = nullptr;
}

static void removeMathFixAtExit() {
	AmigaAGA::mathFixRemove();
}

// No exceptions in ScummVM, but libstdc++'s operator new still throws
// bad_alloc when memory runs out. Uncaught, that ends in terminate() and
// abort(), which skips the exit list: audio process left running in unloaded
// code, screen open, heap gone until reboot. Leave via fatalError() instead.
static void amigaTerminate() {
	static bool inside = false;
	snprintf(s_lastErrorMessage, sizeof(s_lastErrorMessage), "%s",
			 "ScummVM stopped: out of memory.\n"
			 "Close other programs or add Fast RAM.");
	if (!inside && g_system) {
		inside = true;
		g_system->fatalError();		// does not return
	}
	exit(20);
}

// What the tool types of a project icon ask for
struct IconOptions {
	int outputRate;			// OUTPUT_RATE=<Hz>, 0 if missing or outside what Paula can play
	char musicDriver[16];	// MUSIC_DRIVER=<device id> ("camd", ...), empty if missing
	int nativeMT32;			// NATIVE_MT32=true|false, -1 if missing
};

// Reads the tool types of the project icon in 'arg'
static void iconToolTypes(const struct WBArg *arg, IconOptions &opt) {
	opt.outputRate = 0;
	opt.musicDriver[0] = 0;
	opt.nativeMT32 = -1;
	s_iconBase = OpenLibrary("icon.library", 36);
	if (!s_iconBase)
		return;
	BPTR old = CurrentDir(arg->wa_Lock);
	struct DiskObject *dobj = GetDiskObject((STRPTR)arg->wa_Name);
	CurrentDir(old);
	if (dobj) {
		CONST_STRPTR *toolTypes = (CONST_STRPTR *)(void *)dobj->do_ToolTypes;
		const char *value = (const char *)FindToolType(toolTypes, (CONST_STRPTR)"OUTPUT_RATE");
		if (value) {
			const int rate = atoi(value);
			if (rate >= 4000 && rate <= 28000)
				opt.outputRate = rate;
		}
		// a device id as in music_driver=: letters, digits, '_' and '-'
		value = (const char *)FindToolType(toolTypes, (CONST_STRPTR)"MUSIC_DRIVER");
		if (value && value[0] && strlen(value) < sizeof(opt.musicDriver)) {
			size_t i = 0;
			for (; value[i]; i++) {
				const char c = value[i];
				if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
					break;
				opt.musicDriver[i] = (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
			}
			opt.musicDriver[value[i] ? 0 : i] = 0;
		}
		// just NATIVE_MT32 means true
		value = (const char *)FindToolType(toolTypes, (CONST_STRPTR)"NATIVE_MT32");
		if (value)
			opt.nativeMT32 = !(MatchToolValue((CONST_STRPTR)value, (CONST_STRPTR)"false") || MatchToolValue((CONST_STRPTR)value, (CONST_STRPTR)"no") ||
							   MatchToolValue((CONST_STRPTR)value, (CONST_STRPTR)"off") || MatchToolValue((CONST_STRPTR)value, (CONST_STRPTR)"0"));
		FreeDiskObject(dobj);
	}
	CloseLibrary(s_iconBase);
	s_iconBase = nullptr;
}

int main(int argc, char *argv[]) {
	s_mainTask = FindTask(nullptr);
	std::set_terminate(amigaTerminate);

	// KS 3.1 ROM float mul/div crash without FPU, patch before any float use
	AmigaAGA::mathFixInstall();
	atexit(removeMathFixAtExit);

	// WB start: libnix gives argc == 0 and the WBStartup msg as argv, keep
	// that away from the command line parser. A project icon with ScummVM as
	// default tool (the converter's "Play" icon) or a game drawer dropped on
	// our icon turns into --path=<drawer> --auto-detect.
	static char progName[] = "ScummVM";
	static char autoDetect[] = "--auto-detect";
	static char wbPathArg[600];
	static char outputRateArg[32];
	static char musicDriverArg[40];
	static char nativeMT32Arg[] = "--native-mt32", noNativeMT32Arg[] = "--no-native-mt32";
	static char *wbArgv[] = { progName, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
	if (argc == 0) {
		const struct WBStartup *wbStartup = (const struct WBStartup *)argv;
		argc = 1;
		if (wbStartup && wbStartup->sm_NumArgs >= 2 && wbStartup->sm_ArgList[wbStartup->sm_NumArgs - 1].wa_Lock) {
			// last selected icon, anything else still selected (a disk icon
			// in another window, say) comes before it. Project: wa_Lock is
			// the drawer, wa_Name the file. A drawer comes as its own lock
			// with empty name, or as parent lock + name.
			const struct WBArg *arg = &wbStartup->sm_ArgList[wbStartup->sm_NumArgs - 1];
			BPTR dirLock = 0;
			if (arg->wa_Name && arg->wa_Name[0]) {
				BPTR old = CurrentDir(arg->wa_Lock);
				BPTR l = Lock(arg->wa_Name, ACCESS_READ);
				CurrentDir(old);
				if (l) {
					// Examine() wants a longword aligned FIB
					static struct FileInfoBlock fib __attribute__((aligned(4)));
					if (Examine(l, &fib) && fib.fib_DirEntryType > 0)
						dirLock = l;
					else
						UnLock(l);
				}
			}
			strcpy(wbPathArg, "--path=");
			if (NameFromLock(dirLock ? dirLock : arg->wa_Lock, (STRPTR)wbPathArg + 7, sizeof(wbPathArg) - 7)) {
				wbArgv[1] = wbPathArg;
				wbArgv[2] = autoDetect;
				argc = 3;
				// Tool types of the Play icon. OUTPUT_RATE=22050: the
				// converter writes it when the game's audio was converted at
				// 22050 Hz. MUSIC_DRIVER=camd (and NATIVE_MT32=true for an
				// MT-32): music on a MIDI device for this game, whatever
				// scummvm.ini says; as command line options they also come
				// before the per-engine music defaults.
				if (!dirLock) {
					IconOptions icon;
					iconToolTypes(arg, icon);
					if (icon.outputRate) {
						snprintf(outputRateArg, sizeof(outputRateArg), "--output-rate=%d", icon.outputRate);
						wbArgv[argc++] = outputRateArg;
					}
					if (icon.musicDriver[0]) {
						snprintf(musicDriverArg, sizeof(musicDriverArg), "--music-driver=%s", icon.musicDriver);
						wbArgv[argc++] = musicDriverArg;
					}
					if (icon.nativeMT32 >= 0)
						wbArgv[argc++] = icon.nativeMT32 ? nativeMT32Arg : noNativeMT32Arg;
				}
			}
			if (dirLock)
				UnLock(dirLock);
		}
		argv = wbArgv;
	}

	// no "Please insert volume" requesters, they'd open on the WB screen
	// behind ours and hang the game
	struct Process *self = (struct Process *)FindTask(nullptr);
	s_oldWindowPtr = self->pr_WindowPtr;
	s_windowPtrProcess = self;
	atexit(restoreWindowPtrAtExit);
	self->pr_WindowPtr = (APTR)-1;

	g_system = new OSystem_AmigaAGA();
	assert(g_system);

	int res = scummvm_main(argc, argv);
	g_system->destroy();
	g_system = nullptr;

	restoreWindowPtrAtExit();
	return res;
}
