/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_KAPL_H
#define CONV_KAPL_H

#include "source.h"

namespace conv {

/*
 * Double Fine "KAPL" containers of the Remastered / Special Editions, with
 * the classic game inside: tenta.cle (DOTT + Maniac Mansion), monkey1.pak,
 * monkey2.pak, full.data (Full Throttle). Index as read by
 * ScummPAKFile::readIndex (engines/scumm/file_engine.cpp): 20-byte records,
 * 24 with a 64-bit start in Full Throttle.
 */
bool isRemasteredContainer(const std::string &fileName);

struct KaplFile {
	std::string name;		// as stored, '/' separated
	std::string outPath;	// path in the classic game folder, "" = skip
	uint64_t start = 0, length = 0;
};

// classic/<lang>/x -> x, maniac/x -> MANIAC/x, (en/)data/x -> DATA/x,
// (en/)video/x -> VIDEO/x. Remastered audio and graphics are dropped.
// Reads the stream once, front to back, so a deflated container needs no
// temp copy. Returns the number of files written.
int extractRemastered(InStream &in, const std::string &containerName, const std::string &destDir, const Reporter &rep);

// public for the tests
std::vector<KaplFile> parseKaplIndex(const Bytes &head, uint64_t containerSize, bool fullThrottle);

} // namespace conv

#endif
