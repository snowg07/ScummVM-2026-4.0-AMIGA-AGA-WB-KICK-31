/* ScummVM-AGA Convertitore - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "rebuild.h"

#include <cstring>

namespace conv {

namespace {

const int kQueenSbRate = 11840;		// SBSound plays every .SB at this rate
const size_t kQueenSbHeader = 110;	// header of version 104

} // namespace

int queenCompression(RandomAccess &in) {
	if (in.size() < 15)
		return -1;
	uint8_t h[13];
	in.readAt(0, h, sizeof(h));
	if (memcmp(h, "QTBL", 4) != 0)
		return -1;
	return h[12];
}

int rebuildQueen(RandomAccess &in, const std::string &outPath, const Reporter &rep) {
	const int compression = queenCompression(in);
	if (compression <= 0)
		return -1;
	AudioFormat audioFmt;
	switch (compression) {
	case 1: audioFmt = AudioFormat::Mp3; break;
	case 2: audioFmt = AudioFormat::Vorbis; break;
	case 3: audioFmt = AudioFormat::Flac; break;
	default: throw Error(format("QUEEN.1C: compressione %d sconosciuta.", compression));
	}

	uint8_t header[15];
	in.readAt(0, header, sizeof(header));
	const unsigned count = (unsigned)header[13] << 8 | header[14];
	const uint64_t tableEnd = 15 + (uint64_t)count * 21;
	if (count == 0 || tableEnd > in.size())
		throw Error("QUEEN.1C non valido (tabella).");
	Bytes table(count * 21);
	in.readAt(15, table.data(), table.size());

	File out(outPath, "wb");
	header[12] = 0;		// no compression
	out.write(header, sizeof(header));
	out.write(table);	// rewritten at the end with the new offsets and sizes
	uint64_t pos = tableEnd;
	int sounds = 0;
	for (unsigned i = 0; i < count; i++) {
		rep.checkCancel();
		uint8_t *e = &table[i * 21];
		std::string name((const char *)e, strnlen((const char *)e, 12));
		const uint32_t offset = rd32be(e + 13), length = rd32be(e + 17);
		if (e[12] != 1 || (uint64_t)offset + length > in.size())
			throw Error("QUEEN.1C non valido (voce " + name + ").");
		Bytes data(length);
		if (length)
			in.readAt(offset, data.data(), length);
		if (endsWithNoCase(name, ".SB") && length) {
			const Pcm pcm = decodeAudio(data.data(), data.size(), audioFmt, name);
			const Bytes u8 = toUnsigned8(resample(pcm.samples, pcm.rate, kQueenSbRate));
			data.assign(kQueenSbHeader, 0);
			data[2] = 104;	// version, little endian
			data[3] = 0;
			data.insert(data.end(), u8.begin(), u8.end());
			sounds++;
		}
		if (pos + data.size() > 0xFFFFFFFFull)
			throw Error("QUEEN.1C ricostruito oltre 4 GB.");
		wr32be(e + 13, (uint32_t)pos);
		wr32be(e + 17, (uint32_t)data.size());
		out.write(data);
		pos += data.size();
		if (rep.progress)
			rep.progress((double)(i + 1) / count, "QUEEN.1C: " + name);
	}
	out.seek(15);
	out.write(table);
	out.close();
	return sounds;
}

} // namespace conv
