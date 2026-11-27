/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_AUDIO_H
#define CONV_AUDIO_H

#include "util.h"

namespace conv {

/** Mono audio, samples in -1..1. */
struct Pcm {
	std::vector<float> samples;
	int rate = 0;
};

enum class AudioFormat { Unknown, Vorbis, Mp3, Flac, Wav };

/** From the file extension (ogg, mp3, flac, wav). */
AudioFormat audioFormatFromExtension(const std::string &ext);

/** Decodes a whole file in memory and mixes it down to mono. */
Pcm decodeAudio(const uint8_t *data, size_t size, AudioFormat format, const std::string &name);

/** Windowed-sinc resampling (with low-pass filtering when downsampling). */
std::vector<float> resample(const std::vector<float> &in, int inRate, int outRate);

/** Unsigned 8-bit samples with triangular dither. */
Bytes toUnsigned8(const std::vector<float> &in);

/** WAV file: mono, unsigned 8-bit (what tools/ogg2wav.sh makes for the Amiga). */
Bytes makeWav8(const Bytes &u8, int rate);

/** Whole conversion: compressed track -> WAV mono 8 bit 'rate' Hz. */
Bytes convertTrackToWav8(const uint8_t *data, size_t size, AudioFormat format, const std::string &name, int rate = 11025);

} // namespace conv

#endif
