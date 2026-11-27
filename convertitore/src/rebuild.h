/* ScummVM-AGA Convertitore - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_REBUILD_H
#define CONV_REBUILD_H

#include "audio.h"
#include "source.h"

namespace conv {

/**
 * Flight of the Amazon Queen: QUEEN.1C made by ScummVM Tools
 * (compress_queen) with the speech in MP3, Ogg Vorbis or FLAC, which a
 * 68020 cannot decode.
 *
 * Format (engines/queen/version.cpp, resource.cpp): "QTBL", 6 bytes of
 * version, 2 bytes, 1 byte of compression (0 none, 1 MP3, 2 Vorbis,
 * 3 FLAC); BE16 number of entries; per entry 12 bytes of name, 1 byte of
 * bundle, BE32 offset, BE32 size; then the data.
 *
 * Writes the same table with compression 0 and every .SB back as the
 * engine's own format (engines/queen/sound.cpp SBSound): a 110-byte header
 * with version 104 at bytes 2-3, then unsigned 8-bit mono at 11840 Hz.
 *
 * Returns the number of sounds rebuilt, or -1 if the file is not
 * compressed (nothing written: copy it as it is).
 */
int rebuildQueen(RandomAccess &in, const std::string &outPath, const Reporter &rep);

/** Compression byte of a QUEEN.1C header (-1 if it is not one). */
int queenCompression(RandomAccess &in);

} // namespace conv

#endif
