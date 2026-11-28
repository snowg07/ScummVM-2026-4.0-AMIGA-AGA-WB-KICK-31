/* ScummVM-AGA Converter - prepares adventure games for ScummVM on the Amiga 1200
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

/*
 * Flight of the Amazon Queen's QUEEN.1C as made by compress_queen (ScummVM
 * Tools): speech in MP3, Vorbis or FLAC, which a 68020 can't decode.
 * Layout (engines/queen/version.cpp, resource.cpp): "QTBL", version[6], 2 bytes,
 * compression byte at 12 (0 none, 1 MP3, 2 Vorbis, 3 FLAC), BE16 count at 13,
 * 21-byte entries from 15: name[12], bundle, BE32 offset, BE32 size.
 * Output is the same table with compression 0, each .SB back in SBSound's
 * format (engines/queen/sound.cpp): 110-byte header, version 104 at bytes 2-3,
 * then unsigned 8-bit mono at 11840 Hz.
 * Returns how many .SB were rebuilt, -1 if not compressed (nothing written,
 * copy the file as is).
 */
int rebuildQueen(RandomAccess &in, const std::string &outPath, const Reporter &rep);

// compression byte, -1 if not a QUEEN.1C
int queenCompression(RandomAccess &in);

} // namespace conv

#endif
