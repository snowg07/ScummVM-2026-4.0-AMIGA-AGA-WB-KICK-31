/* ScummVM-AGA Converter - prepares adventure games for ScummVM on the Amiga 1200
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

// match from ScummVM's detection tables (gamedb.inc)
struct GameMatch {
	std::string engine;		// "sci", "agos", ...
	std::string gameId;		// "kq4sci", "simon1", ..., empty if only the engine is known
	std::string title;		// "King's Quest IV: ...", or empty
	std::string platform;	// "DOS", "Amiga", ...
	std::string executable;	// "ScummVM-Sierra", ...
	std::string root;		// game folder in the input, "" = top (same form as SourceEntry::path)
	bool exact = false;		// known variant, not just the engine
	bool weak = false;		// one file name only (AGI "logdir"), SCUMM index files win
	bool demo = false;
};

// Non-SCUMM engines only, SCUMM goes by its index files in convert.cpp.
// false if nothing matches. Throws for games ScummVM knows but the port
// can't run (SCI32, 640x480, ...).
bool findGame(const std::vector<SourceEntry> &entries, GameMatch &match);

// "ScummVM-Sierra" etc., empty if no executable has the engine
std::string executableForEngine(const std::string &engine);

// lower case names the detection reads, kept even when they are .exe
std::set<std::string> detectionFileNames(const std::string &engine);

// what the engine needs from data/ (sky.cpt, queen.tbl, ...)
std::vector<std::string> engineDataFiles(const std::string &engine);

} // namespace conv

#endif
