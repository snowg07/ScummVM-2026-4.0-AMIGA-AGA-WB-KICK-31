/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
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

/*
 * MONSTER.SOU (DOTT, Sam & Max, Indy 4 CD, Full Throttle) rebuilt from the
 * ScummVM Tools versions (.so3 MP3, .sog Vorbis, .sof FLAC), which the
 * Amiga build cannot play.
 *
 * compressed (compress_scumm_sou, engines/scumm/sound.cpp): BE32 index size,
 *   then 16 bytes per sound: original offset, data offset after the index,
 *   lip sync tag bytes, audio size (all BE32). Data = tags + compressed audio.
 * original: "SOU " + 4 zero bytes; at each original offset "VCTL",
 *   BE32 8 + tags, the tags, then a Creative VOC file.
 *
 * Sounds stay at their original offsets, the scripts point there.
 * Written as u8 PCM at 'rate' (11025 for Paula). Lip sync tags count 60 Hz
 * timer ticks, not samples, so resampling leaves them alone.
 * Returns the number of sounds.
 */
int rebuildMonsterSou(RandomAccess &in, AudioFormat format, const std::string &outPath, const Reporter &rep, int rate = 11025);

// Creative VOC 1.10 with one 8-bit mono block
Bytes makeVoc8(const Bytes &u8, int rate);

} // namespace conv

#endif
