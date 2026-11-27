/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_SOU_H
#define CONV_SOU_H

#include "audio.h"
#include "source.h"

namespace conv {

/**
 * Rebuilds the original MONSTER.SOU (speech of Day of the Tentacle, Sam &
 * Max, Indiana Jones 4 CD, Full Throttle) from the compressed versions made
 * by ScummVM Tools (monster.so3 = MP3, .sog = Ogg Vorbis, .sof = FLAC), which
 * this ScummVM for the Amiga cannot play.
 *
 * Compressed format (engines/scumm/sound.cpp, compress_scumm_sou):
 *   BE32 index size, then per sound: BE32 original offset, BE32 offset of
 *   its data after the index, BE32 number of lip sync tag bytes, BE32 size
 *   of the compressed audio; the data is tags + compressed audio.
 * Original format: "SOU " + 4 zero bytes, then at each original offset
 *   "VCTL" + BE32 (8 + tags) + tags + a Creative VOC file.
 *
 * Every sound goes back to its original offset (the game scripts refer to
 * them), as 8-bit unsigned PCM at 'rate' Hz (11025: what Paula plays). The
 * lip sync tags use the 60 Hz speech timer, not the sample rate.
 *
 * Returns the number of sounds.
 */
int rebuildMonsterSou(RandomAccess &in, AudioFormat format, const std::string &outPath, const Reporter &rep, int rate = 11025);

/** Original VOC file for 8-bit unsigned mono PCM. */
Bytes makeVoc8(const Bytes &u8, int rate);

} // namespace conv

#endif
