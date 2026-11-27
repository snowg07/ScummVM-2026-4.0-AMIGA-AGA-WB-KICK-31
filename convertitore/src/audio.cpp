/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "audio.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

extern "C" {
int stb_vorbis_decode_memory(const unsigned char *mem, int len, int *channels, int *sample_rate, short **output);
}
#include "../third_party/dr_mp3.h"
#include "../third_party/dr_flac.h"

namespace conv {

static const double kPi = 3.14159265358979323846;


AudioFormat audioFormatFromExtension(const std::string &ext) {
	const std::string e = toLower(ext);
	if (e == "ogg")
		return AudioFormat::Vorbis;
	if (e == "mp3")
		return AudioFormat::Mp3;
	if (e == "flac" || e == "fla")
		return AudioFormat::Flac;
	if (e == "wav")
		return AudioFormat::Wav;
	return AudioFormat::Unknown;
}

static Pcm mixDown(const float *interleaved, uint64_t frames, int channels, int rate) {
	Pcm pcm;
	pcm.rate = rate;
	pcm.samples.resize((size_t)frames);
	for (uint64_t i = 0; i < frames; i++) {
		float s = 0;
		for (int c = 0; c < channels; c++)
			s += interleaved[i * channels + c];
		pcm.samples[i] = s / (float)channels;
	}
	return pcm;
}

static Pcm decodeWav(const uint8_t *d, size_t n, const std::string &name) {
	if (n < 12 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4))
		throw Error("File WAV non valido: " + name);
	int channels = 0, rate = 0, bits = 0, tag = 0;
	const uint8_t *data = nullptr;
	size_t dataLen = 0;
	size_t p = 12;
	while (p + 8 <= n) {
		const uint32_t len = rd32le(d + p + 4);
		const uint8_t *c = d + p + 8;
		if (!memcmp(d + p, "fmt ", 4) && len >= 16) {
			tag = rd16le(c);
			channels = rd16le(c + 2);
			rate = (int)rd32le(c + 4);
			bits = rd16le(c + 14);
			if (tag == 0xFFFE && len >= 26)	// WAVE_FORMAT_EXTENSIBLE: sub-format
				tag = rd16le(c + 24);
		} else if (!memcmp(d + p, "data", 4)) {
			data = c;
			dataLen = std::min<size_t>(len, n - (p + 8));
		}
		p += 8 + len + (len & 1);
	}
	if (!data || channels <= 0 || rate <= 0)
		throw Error("File WAV non valido: " + name);
	const int bytes = bits / 8;
	if (!((tag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (tag == 3 && bits == 32)))
		throw Error(format("Formato WAV non supportato (%d bit, codifica %d): %s", bits, tag, name.c_str()));
	const uint64_t frames = dataLen / (uint64_t)(bytes * channels);
	std::vector<float> tmp((size_t)(frames * channels));
	for (size_t i = 0; i < tmp.size(); i++) {
		const uint8_t *s = data + i * bytes;
		float v;
		if (tag == 3) {
			uint32_t u = rd32le(s);
			memcpy(&v, &u, 4);
		} else if (bits == 8) {
			v = ((int)s[0] - 128) / 128.0f;
		} else if (bits == 16) {
			v = (int16_t)rd16le(s) / 32768.0f;
		} else if (bits == 24) {
			const int32_t x = (int32_t)(((uint32_t)s[0] << 8) | ((uint32_t)s[1] << 16) | ((uint32_t)s[2] << 24)) >> 8;
			v = x / 8388608.0f;
		} else {
			v = (int32_t)rd32le(s) / 2147483648.0f;
		}
		tmp[i] = v;
	}
	return mixDown(tmp.data(), frames, channels, rate);
}

Pcm decodeAudio(const uint8_t *data, size_t size, AudioFormat format, const std::string &name) {
	switch (format) {
	case AudioFormat::Vorbis: {
		int channels = 0, rate = 0;
		short *out = nullptr;
		const int frames = stb_vorbis_decode_memory(data, (int)size, &channels, &rate, &out);
		if (frames < 0 || !out || channels <= 0)
			throw Error("Impossibile decodificare l'audio Ogg Vorbis: " + name);
		std::vector<float> tmp((size_t)frames * channels);
		for (size_t i = 0; i < tmp.size(); i++)
			tmp[i] = out[i] / 32768.0f;
		free(out);
		return mixDown(tmp.data(), (uint64_t)frames, channels, rate);
	}
	case AudioFormat::Mp3: {
		drmp3_config cfg;
		drmp3_uint64 frames = 0;
		float *out = drmp3_open_memory_and_read_pcm_frames_f32(data, size, &cfg, &frames, nullptr);
		if (!out || !cfg.channels)
			throw Error("Impossibile decodificare l'audio MP3: " + name);
		Pcm pcm = mixDown(out, frames, (int)cfg.channels, (int)cfg.sampleRate);
		drmp3_free(out, nullptr);
		return pcm;
	}
	case AudioFormat::Flac: {
		unsigned int channels = 0, rate = 0;
		drflac_uint64 frames = 0;
		float *out = drflac_open_memory_and_read_pcm_frames_f32(data, size, &channels, &rate, &frames, nullptr);
		if (!out || !channels)
			throw Error("Impossibile decodificare l'audio FLAC: " + name);
		Pcm pcm = mixDown(out, frames, (int)channels, (int)rate);
		drflac_free(out, nullptr);
		return pcm;
	}
	case AudioFormat::Wav:
		return decodeWav(data, size, name);
	default:
		throw Error("Formato audio sconosciuto: " + name);
	}
}

std::vector<float> resample(const std::vector<float> &in, int inRate, int outRate) {
	if (inRate == outRate || in.empty())
		return in;
	const double ratio = (double)outRate / inRate;
	// Cut-off a little below the lower Nyquist frequency
	const double cutoff = (ratio < 1.0 ? ratio : 1.0) * 0.92;
	const int half = (int)std::ceil(12.0 / cutoff);		// taps on each side
	const int phases = 512;

	// Polyphase table: Blackman-windowed sinc, sampled at 'phases' fractions
	std::vector<float> table((size_t)phases * (2 * half));
	for (int ph = 0; ph < phases; ph++) {
		const double frac = (double)ph / phases;
		double sum = 0;
		for (int k = 0; k < 2 * half; k++) {
			const double x = (k - half + 1) - frac;	// distance of tap k from the output position
			const double t = x * cutoff;
			const double sinc = (std::fabs(t) < 1e-9) ? 1.0 : std::sin(kPi * t) / (kPi * t);
			const double w = x / half;
			const double win = (std::fabs(w) >= 1.0) ? 0.0 : 0.42 + 0.5 * std::cos(kPi * w) + 0.08 * std::cos(2 * kPi * w);
			const double v = sinc * win * cutoff;
			table[(size_t)ph * 2 * half + k] = (float)v;
			sum += v;
		}
		// unity DC gain for every phase
		for (int k = 0; k < 2 * half; k++)
			table[(size_t)ph * 2 * half + k] = (float)(table[(size_t)ph * 2 * half + k] / sum);
	}

	const size_t outLen = (size_t)((double)in.size() * ratio);
	std::vector<float> out(outLen);
	const int64_t n = (int64_t)in.size();
	for (size_t i = 0; i < outLen; i++) {
		const double pos = i / ratio;
		const int64_t base = (int64_t)std::floor(pos);
		const int ph = (int)((pos - base) * phases);
		const float *h = &table[(size_t)ph * 2 * half];
		double acc = 0;
		const int64_t first = base - half + 1;
		for (int k = 0; k < 2 * half; k++) {
			const int64_t j = first + k;
			if (j >= 0 && j < n)
				acc += in[(size_t)j] * h[k];
		}
		out[i] = (float)acc;
	}
	return out;
}

Bytes toUnsigned8(const std::vector<float> &in) {
	Bytes out(in.size());
	uint32_t seed = 22222;
	for (size_t i = 0; i < in.size(); i++) {
		seed = seed * 1103515245u + 12345u;
		const float r1 = (float)((seed >> 8) & 0xFFFF) / 65536.0f;
		seed = seed * 1103515245u + 12345u;
		const float r2 = (float)((seed >> 8) & 0xFFFF) / 65536.0f;
		const float v = in[i] * 127.5f + 128.0f + (r1 - r2);	// triangular dither, 1 LSB
		const int q = (int)std::floor(v + 0.5f);
		out[i] = (uint8_t)(q < 0 ? 0 : (q > 255 ? 255 : q));
	}
	return out;
}

Bytes makeWav8(const Bytes &u8, int rate) {
	Bytes w;
	w.insert(w.end(), { 'R', 'I', 'F', 'F' });
	put32le(w, (uint32_t)(36 + u8.size() + (u8.size() & 1)));
	w.insert(w.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
	put32le(w, 16);
	put16le(w, 1);			// PCM
	put16le(w, 1);			// mono
	put32le(w, (uint32_t)rate);
	put32le(w, (uint32_t)rate);	// bytes per second
	put16le(w, 1);			// block align
	put16le(w, 8);			// bits
	w.insert(w.end(), { 'd', 'a', 't', 'a' });
	put32le(w, (uint32_t)u8.size());
	w.insert(w.end(), u8.begin(), u8.end());
	if (u8.size() & 1)
		w.push_back(0);
	return w;
}

Bytes convertTrackToWav8(const uint8_t *data, size_t size, AudioFormat format, const std::string &name, int rate) {
	Pcm pcm = decodeAudio(data, size, format, name);
	const std::vector<float> res = resample(pcm.samples, pcm.rate, rate);
	return makeWav8(toUnsigned8(res), rate);
}

} // namespace conv
