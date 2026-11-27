/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "kapl.h"

#include <algorithm>
#include <cstring>
#include <map>

namespace conv {

bool isRemasteredContainer(const std::string &fileName) {
	const std::string n = toLower(baseName(fileName));
	return n == "tenta.cle" || n == "monkey1.pak" || n == "monkey2.pak" || n == "full.data";
}

namespace {

struct Header {
	uint32_t entriesOff, namesOff, dataOff, entriesLen;
};

Header parseHeader(const uint8_t *h, bool ft) {
	if (memcmp(h, "KAPL", 4) != 0)
		throw Error("Il contenitore dell'edizione Remastered non è valido (manca la firma KAPL).");
	Header hd;
	hd.entriesOff = rd32le(h + (ft ? 8 : 12));
	hd.namesOff = rd32le(h + 16);
	hd.dataOff = rd32le(h + 20);
	hd.entriesLen = rd32le(h + 28);
	return hd;
}

/** Classic game path for a container entry, "" when not needed. */
std::string classicPath(const std::string &name, const std::string &language) {
	const std::string l = toLower(name);
	auto rest = [&](size_t n) { return name.substr(n); };
	if (startsWithNoCase(l, "classic/")) {
		std::string r = rest(8);
		const size_t slash = r.find('/');
		if (slash == 2) {	// language folder
			if (toLower(r.substr(0, 2)) != language)
				return std::string();
			r = r.substr(3);
		}
		return r;
	}
	if (startsWithNoCase(l, "maniac/"))
		return "MANIAC/" + rest(7);
	if (startsWithNoCase(l, "data/"))
		return "DATA/" + rest(5);
	if (startsWithNoCase(l, "en/data/"))
		return "DATA/" + rest(8);
	if (startsWithNoCase(l, "video/"))
		return "VIDEO/" + rest(6);
	if (startsWithNoCase(l, "en/video/"))
		return "VIDEO/" + rest(9);
	return std::string();	// remastered graphics and audio: not usable on the Amiga
}

} // namespace

std::vector<KaplFile> parseKaplIndex(const Bytes &head, uint64_t containerSize, bool fullThrottle) {
	if (head.size() < 32)
		throw Error("Il contenitore dell'edizione Remastered è troppo corto.");
	const Header hd = parseHeader(head.data(), fullThrottle);
	const uint32_t recordSize = fullThrottle ? 24 : 20;
	if (hd.entriesLen % recordSize != 0 || (uint64_t)hd.entriesOff + hd.entriesLen > head.size() || hd.namesOff >= head.size())
		throw Error("Indice del contenitore Remastered non valido.");

	std::vector<KaplFile> files;
	const uint32_t count = hd.entriesLen / recordSize;
	size_t nameOff = hd.namesOff;
	std::string languages;
	for (uint32_t i = 0; i < count; i++) {
		const uint8_t *r = &head[hd.entriesOff + i * recordSize];
		KaplFile f;
		f.start = (fullThrottle ? rd64le(r) : rd32le(r)) + hd.dataOff;
		f.length = rd32le(r + (fullThrottle ? 12 : 8));
		const size_t end = std::find(head.begin() + nameOff, head.end(), 0) - head.begin();
		if (end >= head.size())
			throw Error("Indice del contenitore Remastered non valido (nomi).");
		f.name.assign((const char *)&head[nameOff], end - nameOff);
		nameOff = end + 1;
		if (f.start + f.length > containerSize)
			throw Error("Indice del contenitore Remastered non valido (" + f.name + " fuori dal file).");
		files.push_back(f);
	}

	// Classic version: English if present, otherwise the first language found
	std::string language;
	for (const KaplFile &f : files) {
		const std::string l = toLower(f.name);
		if (startsWithNoCase(l, "classic/") && l.size() > 11 && l[10] == '/') {
			const std::string lang = l.substr(8, 2);
			if (language.empty() || lang == "en")
				language = lang;
		}
	}
	// en/data and en/video override data and video
	std::map<std::string, size_t> chosen;
	for (size_t i = 0; i < files.size(); i++) {
		files[i].outPath = classicPath(files[i].name, language);
		if (files[i].outPath.empty())
			continue;
		const std::string key = toLower(files[i].outPath);
		auto it = chosen.find(key);
		if (it == chosen.end() || startsWithNoCase(files[i].name, "en/"))
			chosen[key] = i;
	}
	for (size_t i = 0; i < files.size(); i++) {
		if (files[i].outPath.empty())
			continue;
		if (chosen[toLower(files[i].outPath)] != i)
			files[i].outPath.clear();
	}
	return files;
}

int extractRemastered(InStream &in, const std::string &containerName, const std::string &destDir, const Reporter &rep) {
	const bool ft = toLower(baseName(containerName)) == "full.data";
	const uint64_t size = in.size();

	Bytes head(32);
	in.readExact(head.data(), 32);
	const Header hd = parseHeader(head.data(), ft);
	if (hd.entriesOff >= hd.dataOff || hd.namesOff >= hd.dataOff || hd.dataOff > size)
		throw Error("Formato del contenitore Remastered non previsto (indice dopo i dati): estrai il gioco classico con un altro strumento.");
	head.resize(hd.dataOff);
	in.readExact(head.data() + 32, hd.dataOff - 32);
	uint64_t pos = hd.dataOff;

	std::vector<KaplFile> files = parseKaplIndex(head, size, ft);
	files.erase(std::remove_if(files.begin(), files.end(), [](const KaplFile &f) { return f.outPath.empty(); }), files.end());
	std::sort(files.begin(), files.end(), [](const KaplFile &a, const KaplFile &b) { return a.start < b.start; });
	if (files.empty())
		throw Error("Nel contenitore Remastered non c'è la versione classica del gioco.");

	uint64_t total = 0, done = 0;
	for (const KaplFile &f : files)
		total += f.length;
	std::vector<uint8_t> buf(1 << 18);
	for (const KaplFile &f : files) {
		rep.checkCancel();
		if (f.start < pos)
			throw Error("Contenitore Remastered con file sovrapposti: non supportato.");
		in.skip(f.start - pos);
		pos = f.start;
		const std::string out = joinPath(destDir, f.outPath);
		makeDirs(dirName(out));
		File o(out, "wb");
		uint64_t left = f.length;
		while (left) {
			const size_t n = (size_t)std::min<uint64_t>(left, buf.size());
			in.readExact(buf.data(), n);
			o.write(buf.data(), n);
			left -= n;
			done += n;
			rep.step(total ? (double)done / total : 1.0, "Estrazione del gioco classico: " + f.outPath);
		}
		pos += f.length;
		rep.info("  " + f.name + " -> " + f.outPath);
	}
	return (int)files.size();
}

} // namespace conv
