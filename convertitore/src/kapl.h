/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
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

/**
 * Double Fine "KAPL" containers of the Remastered/Special Editions, which
 * include the classic games: tenta.cle (Day of the Tentacle, with Maniac
 * Mansion), monkey1.pak, monkey2.pak, full.data (Full Throttle).
 * Index format as read by ScummVM (ScummPAKFile::readIndex in
 * engines/scumm/file_engine.cpp); Full Throttle uses 24-byte records with a
 * 64-bit start.
 */
bool isRemasteredContainer(const std::string &fileName);

struct KaplFile {
	std::string name;		// as stored, '/' separated
	std::string outPath;	// where it goes in the classic game folder, "" = not needed
	uint64_t start = 0, length = 0;
};

/**
 * Extracts the classic game from the container into 'destDir':
 * classic/<language>/x -> x, maniac/x -> MANIAC/x, (en/)data/x -> DATA/x,
 * (en/)video/x -> VIDEO/x. The remastered audio and graphics are skipped.
 * Works on a plain stream (read once, in order), so a container compressed
 * in a ZIP needs no temporary copy. Returns the number of files written.
 */
int extractRemastered(InStream &in, const std::string &containerName, const std::string &destDir, const Reporter &rep);

/** Parses the index (exposed for the tests). */
std::vector<KaplFile> parseKaplIndex(const Bytes &head, uint64_t containerSize, bool fullThrottle);

} // namespace conv

#endif
