/* ScummVM-AGA Convertitore - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_GAMES_H
#define CONV_GAMES_H

#include "source.h"
#include "util.h"

#include <set>
#include <string>
#include <vector>

namespace conv {

/** A game found in the input, from ScummVM's detection tables (gamedb.inc). */
struct GameMatch {
	std::string engine;		// ScummVM engine id: "sci", "agos", ...
	std::string gameId;		// "kq4sci", "simon1", ... (empty when only the engine is known)
	std::string title;		// "King's Quest IV: ...", or empty
	std::string platform;	// "DOS", "Amiga", ...
	std::string executable;	// "ScummVM-Sierra", ...
	std::string root;		// folder of the game in the input ("" = top), as in SourceEntry::path
	bool exact = false;		// a known variant (file names and sizes), not just the engine
	bool weak = false;		// matched by one file name only (e.g. AGI "logdir"): SCUMM index files win
	bool demo = false;
};

/**
 * Looks for a game of the engines of the non-SCUMM executables (SCUMM keeps
 * its own detection by index files in convert.cpp).
 * Returns false when nothing is recognised. Throws Error with an Italian
 * message for games ScummVM knows but the AGA port cannot run (SCI32,
 * 640x480 games, ...).
 */
bool findGame(const std::vector<SourceEntry> &entries, GameMatch &match);

/** Executable that holds an engine ("ScummVM-Sierra"), or empty. */
std::string executableForEngine(const std::string &engine);

/** Lower case file names the engine's detection needs (kept even if they are .exe). */
std::set<std::string> detectionFileNames(const std::string &engine);

/** Files of ScummVM-AGA's data/ folder an engine needs (sky.cpt, queen.tbl, ...). */
std::vector<std::string> engineDataFiles(const std::string &engine);

} // namespace conv

#endif
