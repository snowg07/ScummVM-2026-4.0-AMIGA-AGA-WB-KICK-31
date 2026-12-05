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
	std::string input;			// ZIP or folder, UTF-8
	std::string outputDir;		// UTF-8
	std::string gameName;		// drawer/volume name, defaults to the input name
	bool makeLha = true;
	bool makeHdf = true;
	// <name>-standalone.lha, with its own copy of ScummVM
	bool makeStandalone = false;
	bool detectOnly = false;	// identify only, nothing is written
	// music and speech: 11025 Hz, the lightest for a 68020, or 22050 Hz for a
	// 68030 or better (the Play icon then gets OUTPUT_RATE=22050)
	int audioRate = 11025;
	// music on a MIDI device through CAMD: the Play icon gets
	// MUSIC_DRIVER=camd and NATIVE_MT32=true (the device is an MT-32) or
	// NATIVE_MT32=false (General MIDI)
	bool camd = false;
	bool camdMT32 = false;
	// ScummVM-AGA package zip, needed by the HDF and the standalone LHA
	const uint8_t *payload = nullptr;
	size_t payloadSize = 0;
};

struct Result {
	std::string gameName;
	std::string executable;		// "ScummVM", "ScummVM-v7", "ScummVM-Sierra", ...
	std::string engine;			// engine id: "scumm", "sci", ...
	std::string title;			// known non-SCUMM variants only, else empty
	std::string root;			// game folder inside the input (detectOnly)
	std::string lhaPath, hdfPath, standalonePath;
	std::vector<std::string> warnings;
	uint64_t gameBytes = 0;
};

// throws conv::Error with a message for the user
Result convertGame(const Options &opt, const Reporter &rep);

// CD audio as ScummVM looks for it: track1.ogg, track01.flac, ...
bool isAudioTrack(const std::string &fileName);

} // namespace conv

#endif
