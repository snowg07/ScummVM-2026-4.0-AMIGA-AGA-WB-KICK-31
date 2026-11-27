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

// AmigaOS headers last: the NDK inline headers define function-like macros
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

// Library bases are defined here and opened by hand in initBackend(), so
// that libnix does not auto-open them at startup. This keeps the executable
// runnable (for --version, --list-engines, --detect...) on systems or
// emulators without graphics, e.g. amitools' vamos.
struct GfxBase *GfxBase = nullptr;
struct IntuitionBase *IntuitionBase = nullptr;

// Stack size requested from libnix's stack swapping code (linked with
// -Wl,-u,___stkswap). ScummVM engines need far more than the default 4 KB.
unsigned long __stack = 384 * 1024;

extern struct ExecBase *SysBase;

namespace {

const char *const kConfigFile = "PROGDIR:scummvm.ini";
const char *const kLogFile = "PROGDIR:scummvm.log";
const char *const kSavePath = "PROGDIR:saves";

char s_lastErrorMessage[512] = { 0 };
FILE *s_logFile = nullptr;

class AmigaSemaphoreMutex final : public Common::MutexInternal {
public:
	AmigaSemaphoreMutex() {
		memset(&_semaphore, 0, sizeof(_semaphore));
		InitSemaphore(&_semaphore);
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
};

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
}

} // End of anonymous namespace

OSystem_AmigaAGA *g_amigaAGASystem = nullptr;

int main(int argc, char *argv[]);

void amigaAGABacktrace(const char *label) {
	if (gDebugLevel <= 0)
		return;

	// Return addresses point just after a JSR/BSR in our code hunk; the
	// addresses are logged together with &main for tools/profile.py-style
	// mapping on the host.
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
		const bool afterJsr = (ins[-1] & 0xFFC0) == 0x4E80 || (ins[-3] & 0xFFFF) == 0x4EB9 ||
							  (ins[-2] & 0xFF00) == 0x6100 || (ins[-3] & 0xFFFF) == 0x61FF || (ins[-2] & 0xFFF8) == 0x4EA8;
		if (!afterJsr)
			continue;
		len += snprintf(buffer + len, sizeof(buffer) - len, " %lx", (unsigned long)v);
		found++;
	}
	amigaAGATrace("%s", buffer);
}

// The log is written with libnix's stdio, which is not reentrant: only the
// main task writes it (the audio process keeps counters, traced by update()).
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

OSystem_AmigaAGA::OSystem_AmigaAGA() {
	g_amigaAGASystem = this;
	_fsFactory = new AmigaOS3FilesystemFactory();
}

OSystem_AmigaAGA::~OSystem_AmigaAGA() {
	shutdownSystem();
	g_amigaAGASystem = nullptr;
}

void OSystem_AmigaAGA::shutdownSystem() {
	// Stop the audio first (it uses chip RAM buffers and audio channels),
	// then close the screen. AmigaOS does not reclaim any of this on exit.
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

	// Load address, to map program counters (emulator debugger, profiles) to symbols
	amigaAGATrace("main() at %p, main task %p", (void *)&main, (void *)s_mainTask);

	// --debuglevel=4 or more: sample the program counter (see tools/profile.py)
	if (gDebugLevel >= 4) {
		AmigaAGA::profilerStart();
		// exec.library jump table, to name the ROM samples (profile.py --lvo)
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

	// AGA modes are normally enabled by SetPatch; when ScummVM is started
	// from a minimal boot disk (no SetPatch) enable the best chipset here.
	if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) {
		const ULONG before = GfxBase->ChipRevBits0;
		SetChipRev(SETCHIPREV_BEST);
		amigaAGATrace("SetChipRev: %02lx -> %02x", (unsigned long)before, (unsigned)GfxBase->ChipRevBits0);
	}
	// The 256 colour screen cannot be opened without AGA: that failure is
	// reported by the graphics manager. Here we only warn early.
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

	// Defaults tuned for a 14 MHz 68020: no FM synthesis emulation, low
	// output rate, no periodic autosave (it causes long pauses).
	// In the application domain: with --auto-detect the game's domain is
	// already active here, and a value there would look like the user's
	// choice to the per-game defaults (amigaaga-gamedefaults.cpp).
	const Common::String app = Common::ConfigManager::kApplicationDomain;
	if (!ConfMan.hasKey("opl_driver", app))
		ConfMan.set("opl_driver", "null", app);
	if (!ConfMan.hasKey("music_driver", app))
		ConfMan.set("music_driver", "null", app);
	if (!ConfMan.hasKey("autosave_period", app))
		ConfMan.setInt("autosave_period", 0, app);
	// GUI: built-in theme, standard renderer and no BDF font scaling. Font
	// scaling uses floating point maths: with soft-float on a 68020 it made
	// the first theme load take ~90 seconds.
	if (!ConfMan.hasKey("gui_theme"))
		ConfMan.set("gui_theme", "builtin");
	if (!ConfMan.hasKey("gui_renderer"))
		ConfMan.set("gui_renderer", GUI::ThemeEngine::findModeConfigName(GUI::ThemeEngine::kGfxStandard));
	ConfMan.registerDefault("gui_disable_fixed_font_scaling", true);

	// SCUMM v7 games (Full Throttle, The Dig) would cache up to 6 MB of
	// resources: size the cache from the memory free at startup (a quarter,
	// 600 KB .. 6 MB). Can be overridden with amiga_resource_cache=<KB>.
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

		// Short slices keep the audio double buffer fed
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
	// Cheapest music device for the engine about to run (see the .cpp)
	AmigaAGA::applyGameDefaults();
}

void OSystem_AmigaAGA::quit() {
	destroy();
	exit(0);
}

void OSystem_AmigaAGA::fatalError() {
	// Close the screen first so that the requester is visible
	delete _mixerManager;
	_mixerManager = nullptr;
	delete _graphicsManager;
	_graphicsManager = nullptr;

	if (s_lastErrorMessage[0])
		showRequester("ScummVM", s_lastErrorMessage);

	destroy();
	exit(1);
}

void OSystem_AmigaAGA::logMessage(LogMessageType::Type type, const char *message) {
	if (type == LogMessageType::kError)
		snprintf(s_lastErrorMessage, sizeof(s_lastErrorMessage), "%s", message);

	// With --debuglevel, keep a crash-safe log next to the executable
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

	// Started from Workbench: there is no console, use a log file
	if (!s_logFile)
		s_logFile = fopen(kLogFile, "w");
	if (s_logFile) {
		fputs(message, s_logFile);
		fflush(s_logFile);
	}
}

void OSystem_AmigaAGA::messageBox(LogMessageType::Type type, const char *message) {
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
	// Timer callbacks may call delayMillis()/pollEvent(): avoid recursion
	if (_inUpdate)
		return;
	_inUpdate = true;

	// Profiler samples: written every ~2 seconds
	static uint32 s_lastFlush = 0;
	const uint32 now = getMillis();

	// Diagnostics: long gaps between updates starve the audio double buffer
	static uint32 s_lastUpdate = 0;
	if (s_lastUpdate && now - s_lastUpdate > 150)
		amigaAGATrace("update gap %u ms", (unsigned)(now - s_lastUpdate));
	s_lastUpdate = now;
	if (now - s_lastFlush > 2000) {
		s_lastFlush = now;
		AmigaAGA::profilerFlush();
	}

	// Memory trace every ~10 seconds (with --debuglevel)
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

static void removeMathFixAtExit() {
	AmigaAGA::mathFixRemove();
}

// ScummVM is built without exceptions, but operator new of libstdc++ still
// throws std::bad_alloc when memory runs out; nothing catches it, so it ends
// in std::terminate(), whose default abort() skips the exit list: the audio
// process would be left running in unloaded code, the screen open and the
// heap lost until reboot. Leave through fatalError() instead, which stops
// the audio, closes the screen, shows the message and calls exit().
static void amigaTerminate() {
	static bool inside = false;
	snprintf(s_lastErrorMessage, sizeof(s_lastErrorMessage), "%s",
			 "ScummVM si \xe8 fermato: memoria insufficiente.\n"
			 "Chiudi altri programmi o aggiungi Fast RAM.");
	if (!inside && g_system) {
		inside = true;
		g_system->fatalError();		// does not return
	}
	exit(20);
}

int main(int argc, char *argv[]) {
	s_mainTask = FindTask(nullptr);
	std::set_terminate(amigaTerminate);

	// Kickstart 3.1: single precision mul/div of the ROM math library crash
	// on FPU-less machines; patch them before anything uses floats.
	AmigaAGA::mathFixInstall();
	atexit(removeMathFixAtExit);

	// Started from Workbench: libnix passes argc == 0 and the WBStartup
	// message as argv, which ScummVM's command line parser must not see.
	// A project icon whose default tool is ScummVM (like the "Gioca" icon
	// made by the converter), or a game drawer dropped on ScummVM's icon,
	// starts the game in that drawer: --path=<drawer> --auto-detect.
	static char progName[] = "ScummVM";
	static char autoDetect[] = "--auto-detect";
	static char wbPathArg[600];
	static char *wbArgv[] = { progName, nullptr, nullptr, nullptr };
	if (argc == 0) {
		const struct WBStartup *wbStartup = (const struct WBStartup *)argv;
		argc = 1;
		if (wbStartup && wbStartup->sm_NumArgs >= 2 && wbStartup->sm_ArgList[wbStartup->sm_NumArgs - 1].wa_Lock) {
			// The last selected icon (others, like a disk icon still selected
			// in another window, come before it). A project: wa_Lock is its
			// drawer, wa_Name the file. A drawer may come as its own lock with
			// an empty name, or as parent + name.
			const struct WBArg *arg = &wbStartup->sm_ArgList[wbStartup->sm_NumArgs - 1];
			BPTR dirLock = 0;
			if (arg->wa_Name && arg->wa_Name[0]) {
				BPTR old = CurrentDir(arg->wa_Lock);
				BPTR l = Lock(arg->wa_Name, ACCESS_READ);
				CurrentDir(old);
				if (l) {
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
			}
			if (dirLock)
				UnLock(dirLock);
		}
		argv = wbArgv;
	}

	// Never pop up "Please insert volume" requesters: they would open on the
	// Workbench screen, hidden behind ours, and block the game.
	struct Process *self = (struct Process *)FindTask(nullptr);
	APTR oldWindowPtr = self->pr_WindowPtr;
	self->pr_WindowPtr = (APTR)-1;

	g_system = new OSystem_AmigaAGA();
	assert(g_system);

	int res = scummvm_main(argc, argv);
	g_system->destroy();
	g_system = nullptr;

	self->pr_WindowPtr = oldWindowPtr;
	return res;
}
