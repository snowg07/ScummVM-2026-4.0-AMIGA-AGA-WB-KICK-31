/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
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

// mono, samples in -1..1
struct Pcm {
	std::vector<float> samples;
	int rate = 0;
};

enum class AudioFormat { Unknown, Vorbis, Mp3, Flac, Wav };

AudioFormat audioFormatFromExtension(const std::string &ext);

// whole file in memory, mixed down to mono
Pcm decodeAudio(const uint8_t *data, size_t size, AudioFormat format, const std::string &name);

// windowed sinc, low-pass filtered when downsampling
std::vector<float> resample(const std::vector<float> &in, int inRate, int outRate);

// with triangular dither
Bytes toUnsigned8(const std::vector<float> &in);

// mono unsigned 8-bit WAV, like the ones tools/ogg2wav.sh makes
Bytes makeWav8(const Bytes &u8, int rate);

// decode, resample to 'rate', 8-bit mono WAV
Bytes convertTrackToWav8(const uint8_t *data, size_t size, AudioFormat format, const std::string &name, int rate = 11025);

} // namespace conv

#endif
