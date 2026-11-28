/* ScummVM-AGA Converter - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_CONVERT_H
#define CONV_CONVERT_H

#include "util.h"

namespace conv {

struct Options {
	std::string input;			// ZIP file or folder with the game (UTF-8)
	std::string outputDir;		// where the .lha and .hdf go (UTF-8)
	std::string gameName;		// optional: name of the Amiga drawer/volume
	bool makeLha = true;
	bool makeHdf = true;
	/** <name>-standalone.lha: the game with its own copy of ScummVM, nothing to install. */
	bool makeStandalone = false;
	bool detectOnly = false;	// only recognise the game (Result: gameName, executable, engine, title)
	/** ScummVM-AGA package (zip with the executables, data/, docs, ...) for the HDF and the standalone LHA. */
	const uint8_t *payload = nullptr;
	size_t payloadSize = 0;
};

struct Result {
	std::string gameName;
	std::string executable;		// "ScummVM", "ScummVM-v7", "ScummVM-Sierra", ...
	std::string engine;			// ScummVM engine id: "scumm", "sci", ...
	std::string title;			// full title when the variant is known
	std::string root;			// folder of the game in the input (detectOnly)
	std::string lhaPath, hdfPath, standalonePath;
	std::vector<std::string> warnings;
	uint64_t gameBytes = 0;
};

/** The whole conversion. Throws conv::Error with a message for the user. */
Result convertGame(const Options &opt, const Reporter &rep);

/** Name of a CD audio track that ScummVM plays (track1.ogg, track01.flac, ...). */
bool isAudioTrack(const std::string &fileName);

} // namespace conv

#endif
