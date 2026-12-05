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

/*
 * Per-game defaults, set from OSystem::engineInit().
 *
 * music_driver=null is the global default, OPL emulation is way too slow on
 * a 14 MHz 68020. But null also kills the cheap music of engines that only
 * open it through the MIDI device selection (AGI even loses its sfx), so
 * those get the cheapest device that still plays: PCjr or PC speaker square
 * waves, and for the Amiga and Mac versions of SCI and DGDS the device that
 * leads to their Paula sample drivers.
 * Written to the transient domain (cleared after each game), and only if the
 * user picked nothing (cmdline, game options, global other than null/auto).
 * A MIDI device (camd) picked for all games or on the Play icon does not
 * count for the Amiga and Mac versions that need their default to get to
 * Paula.
 * amiga_music_defaults=false in scummvm.ini turns it off.
 *
 * Screen is 320 wide max, so SCI Mac/Win hi-res (640x400) is off too unless
 * the game options want it.
 */

#include "common/scummsys.h"

#if defined(AMIGAAGA)

#include "backends/platform/amigaaga/amigaaga-gamedefaults.h"

#include "common/config-manager.h"
#include "common/platform.h"
#include "common/str.h"

void amigaAGATrace(const char *format, ...);

namespace AmigaAGA {

namespace {

// nullptr keeps the global setting
const char *musicDriverFor(const Common::String &engine, const Common::String &gameId, Common::Platform platform) {
	const bool amigaLike = platform == Common::kPlatformAmiga || platform == Common::kPlatformMacintosh;

	if (engine == "agi") {
		// SOUND_EMU_PCJR, 3 squares + noise, for the Amiga versions too: the
		// "amiga" device is the old Sarien generator (no samples, heavier).
		// Apple II/IIgs/CoCo3 ignore it, DOS AGIv1 is forced to PCjr anyway
		return "pcjr";
	}
	if (engine == "sci") {
		// Amiga/Mac sample drivers hang off MT_ADLIB (sci/sound/music.cpp),
		// no OPL emulation involved
		return amigaLike ? "adlib" : "pcjr";
	}
	if (engine == "dgds") {
		// not pcspk, dgds/sound/music.cpp errors out on it
		return amigaLike ? "adlib" : nullptr;
	}
	if (engine == "gob") {
		// Infogrames/Protracker music is skipped while _noMusic is set, and
		// that goes away with any device.  Not adlib: without an OPL
		// emulator it is "not found" and a message box says so at each start
		return platform == Common::kPlatformAmiga ? "pcspk" : nullptr;
	}
	if (engine == "kyra") {
		// Kyrandia 1-2 DOS have PC speaker tracks (*.PCS)
		if (platform == Common::kPlatformDOS && (gameId == "kyra1" || gameId == "kyra2"))
			return "pcspk";
		return nullptr;
	}
	if (engine == "mads")
		return "pcspk";

	return nullptr;
}

// set on the command line or in the game options?
bool userSet(const char *key, const Common::String &domain) {
	return ConfMan.hasKey(key, Common::ConfigManager::kTransientDomain) || ConfMan.hasKey(key, domain);
}

void applyMusicDefault(const Common::String &domain, const Common::String &engine, const Common::String &gameId,
					   Common::Platform platform) {
	// An unknown id on the command line (a mistyped MUSIC_DRIVER tool type on
	// the Play icon) has been turned into auto by now: drop it, scummvm.ini
	// and the defaults decide as if it was not there
	if (ConfMan.hasKey("music_driver", Common::ConfigManager::kTransientDomain) &&
		ConfMan.get("music_driver", Common::ConfigManager::kTransientDomain) == "auto")
		ConfMan.removeKey("music_driver", Common::ConfigManager::kTransientDomain);
	ConfMan.registerDefault("amiga_music_defaults", true);
	if (!ConfMan.getBool("amiga_music_defaults"))
		return;
	const char *driver = musicDriverFor(engine, gameId, platform);
	if (!driver)
		return;
	// The music of these Amiga and Mac versions is samples played by Paula,
	// and the engine only gets to that driver through the default: with a
	// MIDI device instead (music_driver=camd for all games, MUSIC_DRIVER=camd
	// on the Play icon) they would send their notes to it or go silent.
	const bool paulaOnly = (platform == Common::kPlatformAmiga || platform == Common::kPlatformMacintosh) &&
						   Common::String(driver) == "adlib";
	// user's choice wins (cmdline, game, global). On the command line (and
	// the Play icon) anything counts, null too. In scummvm.ini null/auto
	// don't: the port writes null as the global default, and older builds
	// wrote it to the game domain on --auto-detect
	const Common::String domains[] = { Common::ConfigManager::kTransientDomain, domain, Common::ConfigManager::kApplicationDomain };
	bool camdPassedOver = false;
	for (const Common::String &d : domains) {
		if (!ConfMan.hasKey("music_driver", d))
			continue;
		const Common::String choice = ConfMan.get("music_driver", d);
		if (paulaOnly && choice.equalsIgnoreCase("camd")) {
			camdPassedOver = true;
			continue;
		}
		if (d != Common::ConfigManager::kTransientDomain && (choice == "null" || choice == "auto"))
			continue;
		// the camd that does not count sits in a domain that comes first
		if (camdPassedOver)
			ConfMan.set("music_driver", choice, Common::ConfigManager::kTransientDomain);
		return;
	}
	ConfMan.set("music_driver", driver, Common::ConfigManager::kTransientDomain);
	// SCI/DGDS get to the Amiga/Mac sample drivers via the AdLib device, and
	// that one only shows up with an OPL emulator selected (null hides it).
	// Those drivers never create an OPL, nothing actually gets emulated.
	if ((engine == "sci" || engine == "dgds") && Common::String(driver) == "adlib" && !userSet("opl_driver", domain))
		ConfMan.set("opl_driver", "mame", Common::ConfigManager::kTransientDomain);
	amigaAGATrace("game defaults: %s/%s (%s): music_driver=%s", engine.c_str(), gameId.c_str(),
				  Common::getPlatformCode(platform), driver);
}

void applyScreenDefaults(const Common::String &domain, const Common::String &engine) {
	if (engine == "sci" && !userSet("enable_high_resolution_graphics", domain)) {
		ConfMan.setBool("enable_high_resolution_graphics", false, Common::ConfigManager::kTransientDomain);
		amigaAGATrace("game defaults: sci: enable_high_resolution_graphics=false");
	}
}

} // anonymous namespace

void applyGameDefaults() {
	const Common::String domain = ConfMan.getActiveDomainName();
	if (domain.empty())
		return;
	const Common::String engine = ConfMan.get("engineid", domain);
	const Common::String gameId = ConfMan.get("gameid", domain);
	const Common::Platform platform = Common::parsePlatform(ConfMan.get("platform", domain));
	applyMusicDefault(domain, engine, gameId, platform);
	applyScreenDefaults(domain, engine);
}

} // namespace AmigaAGA

#endif
