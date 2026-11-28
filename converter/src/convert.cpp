/* ScummVM-AGA Converter - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "convert.h"

#include "audio.h"
#include "ffs.h"
#include "games.h"
#include "icon.h"
#include "kapl.h"
#include "lha.h"
#include "rebuild.h"
#include "sou.h"
#include "source.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <memory>
#include <set>

namespace conv {

bool isAudioTrack(const std::string &fileName) {
	const std::string n = toLower(baseName(fileName));
	const std::string ext = extension(n);
	if (ext != "ogg" && ext != "mp3" && ext != "flac" && ext != "fla" && ext != "wav")
		return false;
	const std::string stem = stripExtension(n);
	const size_t t = stem.rfind("track");
	if (t == std::string::npos || t + 5 >= stem.size())
		return false;
	if (t > 0 && stem[t - 1] != '-' && stem[t - 1] != '_' && stem[t - 1] != ' ')
		return false;
	for (size_t i = t + 5; i < stem.size(); i++)
		if (!isdigit((unsigned char)stem[i]))
			return false;
	return true;
}

namespace {

/** Files that show where the game is (the SCUMM index files). */
bool isIndexFile(const std::string &name, std::string &kind) {
	const std::string n = toLower(baseName(name));
	const std::string ext = extension(n);
	if (n == "00.lfl" || n == "000.lfl" || n == "disk01.lec" || ext == "d64") {
		kind = "v1-v5";
		return true;
	}
	if ((ext == "000" && n != "resource.000") || ext == "sm0" || ext == "la0") {	// resource.000: SCI
		kind = n;
		return true;
	}
	if (ext == "he0" || ext == "(a)") {
		kind = "he";
		return true;
	}
	return false;
}

/**
 * Files the game does not need on the Amiga: DOS/Windows programs, shortcuts,
 * the DOSBox and ScummVM of the digital editions. 'keep' are names the
 * engine's detection reads (TROLL.EXE, DREAMWEB.EXE, ...); other engines than
 * SCUMM also keep their programs and overlays (Cruise *.OVL, DGDS SX.OVL, the
 * Sierra *.EXE used for the version, ...).
 */
bool isExcluded(const std::string &path, bool scumm, const std::set<std::string> &keep) {
	const std::string n = toLower(baseName(path));
	const std::string ext = extension(n);
	const std::string lp = "/" + toLower(path);
	if (lp.find("/dosbox") != std::string::npos || lp.find("/scummvm/") != std::string::npos ||
		lp.find("/__support/") != std::string::npos || lp.find("/__redist/") != std::string::npos ||
		lp.find("/commonappdata/") != std::string::npos)
		return true;
	if (startsWithNoCase(n, "goggame") || startsWithNoCase(n, "unins") || startsWithNoCase(n, "scummvm") ||
		n == "desktop.ini" || n == "thumbs.db" || n == ".ds_store" || n == "webcache.zip" || n == "gog.ico")
		return true;
	if (keep.count(n))
		return false;
	static const std::set<std::string> always = { "pif", "lnk", "url", "msi", "info", "pdf", "ico", "cmd" };
	static const std::set<std::string> programs = { "exe", "com", "bat", "dll", "inf", "sys", "ovl", "386" };
	if (always.count(ext))
		return true;
	if (programs.count(ext))
		return scumm || ext == "bat" || ext == "sys" || ext == "386" || ext == "inf";
	return false;
}

/**
 * Audio of the other engines compressed by ScummVM Tools (MP3, Ogg Vorbis,
 * FLAC), which this ScummVM cannot decode. QUEEN.1C is rebuilt instead.
 */
bool isCompressedEngineAudio(const std::string &path) {
	const std::string ext = extension(toLower(baseName(path)));
	static const std::set<std::string> exts = {
		"mp3", "ogg", "fla", "flac", "so3", "sog", "sof", "vo3", "vog", "vof", "cmp"
	};
	return exts.count(ext) > 0;
}

/** SCI audio resources compressed by compress_sci ("MP3 ", "OGG ", "FLAC" at the start). */
bool isCompressedSciAudio(Source &src, const SourceEntry &e) {
	const std::string n = toLower(baseName(e.path));
	if (n != "resource.aud" && n != "resource.sfx" && !startsWithNoCase(n, "audio0") && extension(n) != "aud")
		return false;
	if (e.size < 4)
		return false;
	uint8_t tag[4];
	std::unique_ptr<InStream> in = src.open(e);
	if (in->read(tag, 4) != 4)
		return false;
	return !memcmp(tag, "MP3 ", 4) || !memcmp(tag, "OGG ", 4) || !memcmp(tag, "FLAC", 4);
}

/** Each path component made valid for FFS. */
std::string amigaPath(const std::string &rel) {
	std::string out;
	size_t pos = 0;
	while (pos <= rel.size()) {
		size_t s = rel.find('/', pos);
		if (s == std::string::npos)
			s = rel.size();
		const std::string part = rel.substr(pos, s - pos);
		if (!part.empty())
			out += (out.empty() ? "" : "/") + amigaName(part);
		pos = s + 1;
	}
	return out;
}

std::string latin1Text(const std::string &utf8) {
	std::string t = toLatin1(utf8, true);
	std::string out;
	for (char c : t) {
		if (c == '\n')
			out += '\n';
		else
			out += c;
	}
	return out;
}

Bytes textBytes(const std::string &utf8) {
	const std::string t = latin1Text(utf8);
	return Bytes(t.begin(), t.end());
}

/** Files of the embedded ScummVM-AGA package (zip), without the top folder. */
struct PayloadFile {
	std::string path;	// relative, '/' separated, Latin-1
	Bytes data;
	bool executable = false;
};

std::vector<PayloadFile> readPayload(const uint8_t *data, size_t size) {
	std::vector<PayloadFile> files;
	if (!data || !size)
		return files;
	ZipSource zip(std::unique_ptr<RandomAccess>(new MemoryRandomAccess(data, size)));
	for (const SourceEntry &e : zip.entries()) {
		if (e.isDir)
			continue;
		std::string p = e.path;
		const size_t slash = p.find('/');
		if (startsWithNoCase(p, "ScummVM-AGA/") && slash != std::string::npos)
			p = p.substr(slash + 1);
		PayloadFile f;
		f.path = p;
		f.data = zip.open(e)->readAll();
		f.executable = startsWithNoCase(p, "ScummVM") && p.find('/') == std::string::npos && p.find('.') == std::string::npos;
		files.push_back(std::move(f));
	}
	return files;
}

/**
 * The files of the embedded package that one game needs: its executable, the
 * engine's files in data/ and the documents (not the sources, not the shell
 * scripts). Used by the HDF and by the standalone LHA.
 */
struct GamePackage {
	std::vector<PayloadFile> files;
	std::vector<std::string> missingData;	// data/ files the engine needs and the package lacks
};

GamePackage gamePackage(const Options &opt, const std::string &executable, const std::string &engine) {
	if (!opt.payload || !opt.payloadSize)
		throw Error("The ScummVM-AGA package built into the program is missing.");
	std::set<std::string> dataFiles;
	for (const std::string &d : engineDataFiles(engine))
		dataFiles.insert(d);
	GamePackage pkg;
	bool haveExe = false;
	for (PayloadFile &f : readPayload(opt.payload, opt.payloadSize)) {
		if (startsWithNoCase(f.path, "Source/") || extension(f.path) == "sh")
			continue;
		if (f.executable && f.path != executable)
			continue;
		if (startsWithNoCase(f.path, "data/") && !dataFiles.erase(toLower(baseName(f.path))))
			continue;
		haveExe = haveExe || f.executable;
		pkg.files.push_back(std::move(f));
	}
	if (!haveExe)
		throw Error("The ScummVM-AGA package built into the program does not contain " + executable + ".");
	pkg.missingData.assign(dataFiles.begin(), dataFiles.end());
	return pkg;
}

/** Where the sources are: the HDF and the standalone LHA carry the executable without its sources (GPL). */
const char *const kSourcesText =
	"ScummVM-AGA: unofficial port of ScummVM 2026.4.0 to AGA Amigas.\n"
	"\n"
	"ScummVM and this port are free software, distributed under the GNU\n"
	"General Public License, version 3 or later (see COPYING). The changes\n"
	"to ScummVM and the new files are copyright 2026 Danny Ghost.\n"
	"\n"
	"The corresponding sources, with the instructions to rebuild the\n"
	"executables, are at\n"
	"  https://github.com/snowg07/ScummVM-2026-4.0-AMIGA-AGA-WB-KICK-31\n"
	"(see its Releases page), together with the official ScummVM 2026.4.0\n"
	"sources:\n"
	"  https://downloads.scummvm.org/frs/scummvm/2026.4.0/scummvm-2026.4.0.zip\n";

} // namespace

Result convertGame(const Options &opt, const Reporter &rep) {
	Result res;
	rep.step(0, "Reading the archive");
	std::unique_ptr<Source> src = openSource(opt.input);
	rep.info("Input: " + opt.input + format(" (%u entries)", (unsigned)src->entries().size()));

	// ---- where is the game?
	std::string rootPrefix, kind, container;
	size_t bestDepth = 1000;
	for (const SourceEntry &e : src->entries()) {
		if (e.isDir)
			continue;
		std::string k;
		const size_t depth = std::count(e.path.begin(), e.path.end(), '/');
		if (isIndexFile(e.path, k) && depth < bestDepth) {
			bestDepth = depth;
			rootPrefix = dirName(e.path);
			kind = k;
		}
		if (isRemasteredContainer(e.path) && container.empty())
			container = e.path;
	}
	// The other engines, from ScummVM's detection tables: a known variant wins
	// over SCUMM index files deeper in the archive (SCI's RESOURCE.000, ...)
	GameMatch game;
	bool other = findGame(src->entries(), game);
	const bool scummFound = !kind.empty() || !container.empty();
	if (other && scummFound) {
		const size_t otherDepth = game.root.empty() ? 0 : 1 + std::count(game.root.begin(), game.root.end(), '/');
		const size_t scummDepth = container.empty() ? bestDepth : std::min(bestDepth, (size_t)std::count(container.begin(), container.end(), '/'));
		other = !game.weak && otherDepth <= scummDepth;
	}
	if (!other) {
		if (kind == "he")
			throw Error("This is a Humongous game (Putt-Putt, Freddi Fish, ...): ScummVM for Amiga AGA does not support it.");
		if (startsWithNoCase(kind, "comi."))
			throw Error("The Curse of Monkey Island (SCUMM v8, 640x480) does not run on ScummVM for Amiga AGA.");
		if (!scummFound)
			throw Error("The archive holds no game that ScummVM for Amiga AGA can run: there is no SCUMM game "
						"(index files such as TENTACLE.000, MONKEY.000, 00.LFL, FT.LA0) and none of the other engines "
						"(Sierra, Westwood, Adventure Soft, Revolution, Coktel, Delphine, ...). Check that the archive "
						"holds the game's files and not its installer.");
	}

	// ---- name and executable
	std::string name = opt.gameName.empty() ? latin1Text(src->label) : latin1Text(opt.gameName);
	// 25 characters: the drawer's icon "<name>.info" must fit in the 30 of AmigaDOS,
	// or it gets shortened and no longer belongs to the drawer
	name = amigaName(name, 25);
	res.gameName = name;
	std::string engine = "scumm";
	if (other) {
		engine = game.engine;
		res.executable = game.executable;
		rootPrefix = game.root;
		container.clear();
		kind.clear();
		const std::string what = game.title.empty() ? "a game of the \"" + engine + "\" engine" :
			game.title + (game.platform.empty() || game.platform == "DOS" ? "" : " (" + game.platform + ")") + (game.demo ? ", demo" : "");
		rep.info("Detected: " + what + (game.exact ? "" : " (version not in the list: it may not work)"));
	} else {
		const std::string k = toLower(kind);
		const bool v7 = startsWithNoCase(k, "ft.") || startsWithNoCase(k, "dig.") || toLower(baseName(container)) == "full.data";
		res.executable = v7 ? "ScummVM-v7" : "ScummVM";
	}
	res.engine = engine;
	res.title = game.title;
	const bool scumm = !other;
	const std::set<std::string> keep = other ? detectionFileNames(engine) : std::set<std::string>();
	rep.info("Game: " + latin1ToUtf8(name) + "  (executable " + res.executable + ")");
	if (opt.detectOnly) {
		res.root = rootPrefix;
		return res;
	}

	makeDirs(opt.outputDir);
	const std::string staging = joinPath(opt.outputDir, latin1ToUtf8(name) + ".tmp");
	removeTree(staging);
	const std::string gameDir = joinPath(staging, latin1ToUtf8(name));
	makeDirs(gameDir);
	struct Cleanup {
		std::string dir;
		~Cleanup() { removeTree(dir); }
	} cleanup{ staging };

	// ---- copy and convert
	std::set<std::string> written;	// lower case Amiga paths (FFS is case insensitive)
	std::vector<std::pair<std::string, std::string>> files;	// Amiga path, file on disk
	auto stagePath = [&](const std::string &amigaRel) {
		return joinPath(gameDir, latin1ToUtf8(amigaRel));
	};
	auto claim = [&](const std::string &amigaRel) {
		if (!written.insert(toLower(amigaRel)).second) {
			res.warnings.push_back("Repeated name (case does not matter on the Amiga), skipped: " + latin1ToUtf8(amigaRel));
			return false;
		}
		return true;
	};

	uint64_t total = 0, done = 0;
	for (const SourceEntry &e : src->entries())
		if (!e.isDir)
			total += e.size;

	if (kind.empty() && !container.empty()) {
		// Remastered / Special Edition: the classic game inside the container
		rep.info("Remastered/Special Edition: extracting the classic game from " + latin1ToUtf8(container));
		const SourceEntry *ce = nullptr;
		for (const SourceEntry &e : src->entries())
			if (e.path == container)
				ce = &e;
		std::unique_ptr<InStream> in = src->open(*ce);
		Reporter sub = rep;
		sub.progress = [&](double f, const std::string &w) { rep.step(0.6 * f, w); };
		const int n = extractRemastered(*in, container, gameDir, sub);
		rep.info(format("  %d files extracted", n));
		for (const std::string &rel : listTree(gameDir)) {
			if (rel.back() == '/')
				continue;
			const std::string a = toLatin1(rel, true);
			claim(a);
		}
	} else {
		const std::string prefix = rootPrefix.empty() ? std::string() : rootPrefix + "/";
		std::map<std::string, int> sanAudio;	// SAN movies with separate audio (compressed by ScummVM Tools)
		std::vector<std::string> skippedAudio;	// compressed audio of the other engines
		for (const SourceEntry &e : src->entries()) {
			rep.checkCancel();
			if (e.isDir || (!prefix.empty() && !startsWithNoCase(e.path, prefix)))
				continue;
			const std::string rel = e.path.substr(prefix.size());
			const std::string disp = latin1ToUtf8(rel);
			const std::string ext = extension(rel);
			if (isExcluded(rel, scumm, keep)) {
				done += e.size;
				continue;
			}
			rep.step(total ? 0.6 * done / total : 0, "Copying: " + disp);

			if (isAudioTrack(rel) && !(ext == "wav" && e.size < 64)) {
				const std::string out = amigaPath(stripExtension(rel) + ".wav");
				if (!claim(out))
					continue;
				Bytes data = src->open(e)->readAll();
				const Bytes wav = convertTrackToWav8(data.data(), data.size(), audioFormatFromExtension(ext), disp);
				makeDirs(dirName(stagePath(out)));
				writeWholeFile(stagePath(out), wav);
				rep.info(format("  audio track %s -> %s (8 bit, 11025 Hz, %u KB)", disp.c_str(),
								latin1ToUtf8(out).c_str(), (unsigned)(wav.size() >> 10)));
			} else if (engine == "queen" && toLower(baseName(rel)) == "queen.1c" && e.size > 15) {
				const std::string out = amigaPath(rel);
				if (!claim(out))
					continue;
				std::unique_ptr<RandomAccess> ra = src->openRandom(e);
				std::string tmp;
				if (!ra) {
					tmp = joinPath(staging, "compressed.tmp");
					std::unique_ptr<InStream> in = src->open(e);
					copyToFile(*in, tmp);
					ra.reset(new FileRandomAccess(tmp));
				}
				makeDirs(dirName(stagePath(out)));
				Reporter sub = rep;
				sub.progress = [&](double fr, const std::string &w) {
					rep.step(0.6 * done / std::max<uint64_t>(total, 1), w + format(" (%.0f%%)", fr * 100));
				};
				const int n = rebuildQueen(*ra, stagePath(out), sub);
				if (n < 0) {
					std::unique_ptr<InStream> in = src->open(e);
					copyToFile(*in, stagePath(out));
				} else {
					rep.info(format("  speech %s: %d sounds rebuilt (8 bit, 11840 Hz, as on the CD)", disp.c_str(), n));
				}
				ra.reset();
				if (!tmp.empty())
					removeFile(tmp);
			} else if (!scumm && !isAudioTrack(rel) && isCompressedEngineAudio(rel)) {
				skippedAudio.push_back(disp);
			} else if (!scumm && engine == "sci" && isCompressedSciAudio(*src, e)) {
				skippedAudio.push_back(disp);
			} else if (scumm && (ext == "so3" || ext == "sog" || ext == "sof")) {
				const std::string out = amigaPath(stripExtension(rel) + ".sou");
				if (!claim(out))
					continue;
				const AudioFormat f = ext == "so3" ? AudioFormat::Mp3 : ext == "sog" ? AudioFormat::Vorbis : AudioFormat::Flac;
				std::unique_ptr<RandomAccess> ra = src->openRandom(e);
				std::string tmp;
				if (!ra) {
					tmp = joinPath(staging, "compressed.tmp");
					std::unique_ptr<InStream> in = src->open(e);
					copyToFile(*in, tmp);
					ra.reset(new FileRandomAccess(tmp));
				}
				makeDirs(dirName(stagePath(out)));
				Reporter sub = rep;
				sub.progress = [&](double fr, const std::string &w) { rep.step(0.6 * done / std::max<uint64_t>(total, 1), w + format(" (%.0f%%)", fr * 100)); };
				const int n = rebuildMonsterSou(*ra, f, stagePath(out), sub);
				ra.reset();
				if (!tmp.empty())
					removeFile(tmp);
				rep.info(format("  speech %s -> %s: %d sounds rebuilt (8 bit, 11025 Hz)", disp.c_str(), latin1ToUtf8(out).c_str(), n));
			} else {
				const std::string out = amigaPath(rel);
				if (!claim(out))
					continue;
				if (scumm && (ext == "ogg" || ext == "mp3" || ext == "flac"))
					sanAudio[toLower(stripExtension(rel))] |= 1;
				if (scumm && ext == "san")
					sanAudio[toLower(stripExtension(rel))] |= 2;
				makeDirs(dirName(stagePath(out)));
				std::unique_ptr<InStream> in = src->open(e);
				copyToFile(*in, stagePath(out));
			}
			done += e.size;
		}
		if (!skippedAudio.empty()) {
			std::string list;
			for (size_t k = 0; k < skippedAudio.size() && k < 5; k++)
				list += (k ? ", " : "") + skippedAudio[k];
			if (skippedAudio.size() > 5)
				list += format(" and %u more", (unsigned)(skippedAudio.size() - 5));
			res.warnings.push_back("Audio compressed with ScummVM Tools (MP3/Ogg/FLAC), which ScummVM for Amiga cannot "
								   "read: files skipped (" + list + "). Use the game's original, uncompressed files "
								   "to get speech and sound effects.");
		}
		for (const auto &kv : sanAudio)
			if (kv.second == 3)
				res.warnings.push_back("Movie with separate audio (compressed with ScummVM Tools), not supported: " + latin1ToUtf8(kv.first) + ".san");
	}

	// ---- launcher: project icon "Play" in the game drawer
	const std::string play = joinPath(gameDir, "Play");
	writeWholeFile(play, textBytes(
		"Double-click the \"Play\" icon to start " + latin1ToUtf8(name) + " with " + res.executable + ".\n"
		"\n"
		"From the Shell:\n"
		"  " + res.executable + " --path=<this drawer> --auto-detect\n"
		"\n"
		"Prepared by the ScummVM-AGA Converter.\n"));
	for (const std::string &rel : listTree(gameDir))
		if (rel.back() != '/')
			res.gameBytes += fileSize(joinPath(gameDir, rel));

	// An output interrupted by an error or by "Cancel" is not left half written
	struct PartialOutput {
		std::string path;
		bool done = false;
		~PartialOutput() {
			if (!done && !path.empty())
				removeFile(path);
		}
	};

	// The formats share the second part of the progress bar
	const int formats = (opt.makeLha ? 1 : 0) + (opt.makeHdf ? 1 : 0) + (opt.makeStandalone ? 1 : 0);
	const double span = 0.4 / std::max(formats, 1);
	double base = 0.6;

	// The package files of this game, read once for the HDF and the standalone LHA
	std::unique_ptr<GamePackage> pkg;
	auto package = [&]() -> const GamePackage & {
		if (!pkg) {
			pkg.reset(new GamePackage(gamePackage(opt, res.executable, engine)));
			for (const std::string &d : pkg->missingData)
				res.warnings.push_back("The built-in package does not contain data/" + d + ", which the game needs.");
		}
		return *pkg;
	};

	// The game drawer into an LHA archive, except the top level file 'skip'
	auto addGameTree = [&](LhaWriter &lha, double from, double to, const std::string &skip) {
		const std::vector<std::string> tree = listTree(gameDir);
		size_t i = 0;
		for (const std::string &rel : tree) {
			rep.checkCancel();
			const std::string a = toLatin1(rel, true);
			if (rel.back() == '/') {
				lha.addDirectory(name + "/" + a.substr(0, a.size() - 1));
			} else if (a != skip) {
				Reporter sub = rep;
				lha.addFile(name + "/" + a, joinPath(gameDir, rel), sub);
			}
			rep.step(from + (to - from) * (++i) / tree.size(), "LHA archive: " + rel);
		}
	};

	// ---- LHA
	PartialOutput lhaOut, hdfOut, standaloneOut;
	if (opt.makeLha) {
		rep.step(base, "Creating the LHA archive");
		res.lhaPath = joinPath(opt.outputDir, latin1ToUtf8(name) + ".lha");
		lhaOut.path = res.lhaPath;
		LhaWriter lha(res.lhaPath);
		lha.addData(name + ".info", makeIcon(IconKind::Drawer));
		lha.addDirectory(name);
		addGameTree(lha, base, base + span, "");
		lha.addData(name + "/Play.info", makeIcon(IconKind::Project, "ScummVM:" + res.executable));
		lha.close();
		rep.info("Created " + res.lhaPath);
		base += span;
	}

	// ---- HDF
	if (opt.makeHdf) {
		rep.step(base, "Creating the HDF disk");
		const GamePackage &p = package();
		res.hdfPath = joinPath(opt.outputDir, latin1ToUtf8(name) + ".hdf");
		hdfOut.path = res.hdfPath;
		const std::string volume = amigaName(name, 30);
		FfsImage img(volume);
		img.addData("disk.info", makeIcon(IconKind::Disk));
		// only what this game needs: its executable, the engine's files in data/, the documents
		for (const PayloadFile &f : p.files) {
			img.addData(f.path, f.data);
			if (f.executable)
				img.addData(f.path + ".info", makeIcon(IconKind::Tool));
		}
		img.addData("Sources.txt", textBytes(kSourcesText));
		img.addDirectory("saves");
		img.addData(name + ".info", makeIcon(IconKind::Drawer));
		img.addDirectory(name);
		for (const std::string &rel : listTree(gameDir)) {
			const std::string a = toLatin1(rel, true);
			if (rel.back() == '/')
				img.addDirectory(name + "/" + a.substr(0, a.size() - 1));
			else
				img.addFile(name + "/" + a, joinPath(gameDir, rel));
		}
		img.addData(name + "/Play.info", makeIcon(IconKind::Project, volume + ":" + res.executable));
		// room for saves and the configuration: 10% of the game, at least 2 MB
		const uint64_t freeBytes = std::max<uint64_t>(2 * 1024 * 1024, res.gameBytes / 10);
		Reporter sub = rep;
		sub.progress = [&](double f, const std::string &w) { rep.step(base + span * f, w); };
		img.write(res.hdfPath, freeBytes, sub);
		rep.info("Created " + res.hdfPath + format(" (%u MB, volume %s:)", (unsigned)(fileSize(res.hdfPath) >> 20), latin1ToUtf8(volume).c_str()));
		base += span;
	}

	// ---- Standalone LHA: the game drawer with its own copy of ScummVM in the
	// drawer "ScummVM" inside it, which is the executable's PROGDIR: (scummvm.ini,
	// saves/ and data/ go there). The "Play" icon names it relative to the game
	// drawer, so the archive works wherever it is unpacked, without installing
	// ScummVM-AGA or the ScummVM: assign.
	if (opt.makeStandalone) {
		rep.step(base, "Creating the standalone LHA archive");
		const GamePackage &p = package();
		res.standalonePath = joinPath(opt.outputDir, latin1ToUtf8(name) + "-standalone.lha");
		standaloneOut.path = res.standalonePath;
		const std::string svm = name + "/ScummVM";
		LhaWriter lha(res.standalonePath);
		lha.addData(name + ".info", makeIcon(IconKind::Drawer));
		lha.addDirectory(name);
		addGameTree(lha, base, base + span * 0.7, "Play");
		lha.addData(name + "/Play", textBytes(
			"Double-click the \"Play\" icon to start " + latin1ToUtf8(name) + ".\n"
			"\n"
			"ScummVM is included, in the ScummVM drawer next to this icon: nothing\n"
			"needs to be installed. Saved games and settings are kept there too.\n"
			"\n"
			"From the Shell, in this drawer:\n"
			"  ScummVM/" + res.executable + " --path=<this drawer> --auto-detect\n"
			"\n"
			"Prepared by the ScummVM-AGA Converter.\n"));
		lha.addData(name + "/Play.info", makeIcon(IconKind::Project, "ScummVM/" + res.executable));
		lha.addData(svm + ".info", makeIcon(IconKind::Drawer));
		lha.addDirectory(svm);
		std::set<std::string> dirs;
		size_t i = 0;
		for (const PayloadFile &f : p.files) {
			rep.checkCancel();
			const std::string d = dirName(f.path);
			if (!d.empty() && dirs.insert(d).second)
				lha.addDirectory(svm + "/" + d);
			lha.addData(svm + "/" + f.path, f.data);
			if (f.executable)
				lha.addData(svm + "/" + f.path + ".info", makeIcon(IconKind::Tool));
			else if (f.path == "README-AGA.txt")
				lha.addData(svm + "/README-AGA.txt.info", makeIcon(IconKind::Project, "SYS:Utilities/MultiView"));
			rep.step(base + span * (0.7 + 0.3 * (++i) / p.files.size()), "Standalone LHA archive: ScummVM/" + latin1ToUtf8(f.path));
		}
		lha.addData(svm + "/Sources.txt", textBytes(kSourcesText));
		lha.addDirectory(svm + "/saves");
		lha.close();
		rep.info("Created " + res.standalonePath);
		base += span;
	}

	lhaOut.done = hdfOut.done = standaloneOut.done = true;
	rep.step(1.0, "Done");
	return res;
}

} // namespace conv
