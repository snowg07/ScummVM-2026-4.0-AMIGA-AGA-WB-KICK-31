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
 * Per-game defaults chosen when an engine starts (OSystem::engineInit()).
 *
 * The backend sets music_driver=null globally: the AdLib (OPL) emulation is
 * far too heavy for a 14 MHz 68020. But "null" also silences the cheap
 * music paths of some engines, which only open them through the MIDI device
 * selection (AGI even loses its sound effects). Here each engine gets the
 * cheapest device that still plays its music: the Amiga/Paula drivers of
 * the Amiga versions, the PCjr or PC speaker square waves of the PC ones.
 *
 * The value goes in the transient domain, which is cleared after each game,
 * and only when the user did not choose a driver (command line, game
 * options, or a global value other than null/auto).
 * amiga_music_defaults=false in scummvm.ini turns this off.
 *
 * The screen is at most 320 pixels wide: the SCI hi-res fonts and
 * graphics of the Mac and Windows versions (640x400) are turned off unless
 * the game's options ask for them.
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

/** Cheapest music device that still plays music, or nullptr to keep the global choice. */
const char *musicDriverFor(const Common::String &engine, const Common::String &gameId, Common::Platform platform) {
	const bool amigaLike = platform == Common::kPlatformAmiga || platform == Common::kPlatformMacintosh;

	if (engine == "agi") {
		// Apple II/IIgs/CoCo3 ignore the device; DOS AGIv1 is forced to PCjr
		if (platform == Common::kPlatformAmiga)
			return "amiga";		// SOUND_EMU_AMIGA (sampled instruments)
		return "pcjr";			// SOUND_EMU_PCJR: 3 square waves + noise
	}
	if (engine == "sci") {
		// The Amiga/Mac sample drivers are reached through MT_ADLIB
		// (engines/sci/sound/music.cpp), no OPL emulation involved
		return amigaLike ? "adlib" : "pcjr";
	}
	if (engine == "dgds") {
		// Never pcspk: dgds/sound/music.cpp treats it as an error
		return amigaLike ? "adlib" : nullptr;
	}
	if (engine == "gob") {
		// Infogrames/Protracker music is skipped while _noMusic is set
		return platform == Common::kPlatformAmiga ? "adlib" : nullptr;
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

/** A value of the user (command line or game options) for 'key'. */
bool userSet(const char *key, const Common::String &domain) {
	return ConfMan.hasKey(key, Common::ConfigManager::kTransientDomain) || ConfMan.hasKey(key, domain);
}

void applyMusicDefault(const Common::String &domain, const Common::String &engine, const Common::String &gameId,
					   Common::Platform platform) {
	ConfMan.registerDefault("amiga_music_defaults", true);
	if (!ConfMan.getBool("amiga_music_defaults"))
		return;
	// A choice of the user wins: command line, game options, global options.
	// "null" and "auto" in the game's domain do not count: earlier versions
	// of this port wrote the global "null" there when a game was started
	// with --auto-detect (amiga_music_defaults=false turns all this off).
	if (ConfMan.hasKey("music_driver", Common::ConfigManager::kTransientDomain))
		return;
	if (ConfMan.hasKey("music_driver", domain)) {
		const Common::String own = ConfMan.get("music_driver", domain);
		if (own != "null" && own != "auto")
			return;
	}
	if (ConfMan.hasKey("music_driver", Common::ConfigManager::kApplicationDomain)) {
		const Common::String global = ConfMan.get("music_driver", Common::ConfigManager::kApplicationDomain);
		if (global != "null" && global != "auto")
			return;
	}
	const char *driver = musicDriverFor(engine, gameId, platform);
	if (!driver)
		return;
	ConfMan.set("music_driver", driver, Common::ConfigManager::kTransientDomain);
	// SCI and DGDS reach their Amiga/Mac sample drivers through an AdLib device, which
	// only exists with an OPL emulator selected; those drivers never create
	// one, so nothing is emulated (opl_driver=null hides the AdLib device)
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
