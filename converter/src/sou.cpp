/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "sou.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace conv {

static uint8_t vocRateByte(int rate) {
	// rates ScummVM's getSampleRateFromVOCRate() maps back exactly
	if (rate == 11025)
		return 0xA5;
	if (rate == 22050)
		return 0xD3;
	const int d = 256 - (int)std::lround(1000000.0 / rate);
	return (uint8_t)std::max(0, std::min(255, d));
}

Bytes makeVoc8(const Bytes &u8, int rate) {
	Bytes v;
	const char sig[] = "Creative Voice File\x1A";
	v.insert(v.end(), sig, sig + 20);
	put16le(v, 0x001A);			// header size
	put16le(v, 0x010A);			// version 1.10
	put16le(v, 0x1129);			// ~version + 0x1234
	// block 1 (sound data): 24-bit length, rate byte, codec
	const uint32_t len = (uint32_t)u8.size() + 2;
	v.push_back(1);
	v.push_back((uint8_t)len);
	v.push_back((uint8_t)(len >> 8));
	v.push_back((uint8_t)(len >> 16));
	v.push_back(vocRateByte(rate));
	v.push_back(0);				// 8-bit PCM
	v.insert(v.end(), u8.begin(), u8.end());
	v.push_back(0);				// terminator
	return v;
}

int rebuildMonsterSou(RandomAccess &in, AudioFormat audioFormat, const std::string &outPath, const Reporter &rep, int rate) {
	uint8_t hdr[4];
	in.readAt(0, hdr, 4);
	const uint32_t idxSize = rd32be(hdr);
	if (idxSize == 0 || idxSize % 16 != 0 || (uint64_t)idxSize + 4 > in.size())
		throw Error("Invalid ScummVM Tools compressed audio file (index).");

	struct Entry {
		uint32_t orgOffset, newOffset, tags, compSize;
	};
	Bytes idx(idxSize);
	in.readAt(4, idx.data(), idxSize);
	std::vector<Entry> entries;
	for (uint32_t i = 0; i < idxSize; i += 16) {
		Entry e;
		e.orgOffset = rd32be(&idx[i]);
		e.newOffset = rd32be(&idx[i + 4]) + idxSize + 4;
		e.tags = rd32be(&idx[i + 8]);
		e.compSize = rd32be(&idx[i + 12]);
		if ((uint64_t)e.newOffset + e.tags + e.compSize > in.size() || e.orgOffset < 8)
			throw Error("Invalid ScummVM Tools compressed audio file (sound outside the file).");
		entries.push_back(e);
	}
	std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.orgOffset < b.orgOffset; });

	File out(outPath, "wb");
	const uint8_t sou[8] = { 'S', 'O', 'U', ' ', 0, 0, 0, 0 };
	out.write(sou, 8);
	uint64_t pos = 8;
	std::vector<uint8_t> zeros(65536, 0);
	int truncated = 0;

	for (size_t i = 0; i < entries.size(); i++) {
		rep.checkCancel();
		const Entry &e = entries[i];
		if (e.orgOffset < pos)
			throw Error("Invalid ScummVM Tools compressed audio file (overlapping sounds).");
		while (pos < e.orgOffset) {
			const size_t n = (size_t)std::min<uint64_t>(zeros.size(), e.orgOffset - pos);
			out.write(zeros.data(), n);
			pos += n;
		}

		Bytes tags(e.tags);
		if (e.tags)
			in.readAt(e.newOffset, tags.data(), e.tags);
		Bytes comp(e.compSize);
		in.readAt(e.newOffset + e.tags, comp.data(), e.compSize);
		Pcm pcm = decodeAudio(comp.data(), comp.size(), audioFormat, format("sound %u", (unsigned)i));
		Bytes u8 = toUnsigned8(resample(pcm.samples, pcm.rate, rate));

		// must end before the next sound (decoded MP3 comes out a bit longer)
		const uint64_t limit = (i + 1 < entries.size()) ? entries[i + 1].orgOffset : UINT64_MAX;
		const uint64_t fixed = 8 + e.tags + 26 + 6 + 1;	// VCTL, tags, VOC header, block header, terminator
		if (pos + fixed + u8.size() > limit) {
			if (pos + fixed > limit)
				throw Error("Invalid ScummVM Tools compressed audio file (not enough room).");
			u8.resize((size_t)(limit - pos - fixed));
			truncated++;
		}

		Bytes chunk;
		chunk.insert(chunk.end(), { 'V', 'C', 'T', 'L' });
		put32be(chunk, e.tags + 8);
		chunk.insert(chunk.end(), tags.begin(), tags.end());
		const Bytes voc = makeVoc8(u8, rate);
		chunk.insert(chunk.end(), voc.begin(), voc.end());
		out.write(chunk);
		pos += chunk.size();

		if (i % 50 == 0)
			rep.step((double)i / entries.size(), format("Sounds: %u of %u", (unsigned)i, (unsigned)entries.size()));
	}
	if (truncated)
		rep.info(format("  %d sounds shortened by a few samples to fit in the original space.", truncated));
	return (int)entries.size();
}

} // namespace conv
