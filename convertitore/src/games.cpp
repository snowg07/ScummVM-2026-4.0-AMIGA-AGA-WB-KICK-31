/* ScummVM-AGA Convertitore - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "games.h"

#include <algorithm>
#include <map>

namespace conv {

namespace {

struct GameDbFile {
	const char *name;	// lower case, may contain '/' (file in a subfolder of the game)
	int size;			// -1: any
};

struct GameDbEntry {
	const char *engine;
	const char *gameId;
	const char *title;
	const char *platform;
	bool demo;
	const char *unsupported;	// reason, or "" for games the port runs
	const char *executable;
	int firstFile, numFiles;
};

struct GameDbEngine {
	const char *engine;
	const char *executable;
};

#include "gamedb.inc"

const size_t kNumGames = sizeof(kGameDb) / sizeof(kGameDb[0]);

/** Files of the input by folder (all lower case). */
struct DirIndex {
	std::map<std::string, std::map<std::string, uint64_t>> files;	// folder -> name -> size
	std::map<std::string, std::string> realDir;						// folder -> path as in the input
	std::map<std::string, std::vector<std::string>> dirsOf;			// name -> folders holding it
};

DirIndex buildIndex(const std::vector<SourceEntry> &entries) {
	DirIndex idx;
	for (const SourceEntry &e : entries) {
		if (e.isDir)
			continue;
		const std::string dir = dirName(e.path);
		const std::string ldir = toLower(dir), name = toLower(baseName(e.path));
		idx.files[ldir][name] = e.size;
		idx.realDir[ldir] = dir;
		idx.dirsOf[name].push_back(ldir);
	}
	return idx;
}

std::string joinLower(const std::string &dir, const std::string &rel) {
	return dir.empty() ? rel : dir + "/" + rel;
}

/** Size of <dir>/<rel> (rel may contain '/'), or -1 when missing. */
int64_t lookup(const DirIndex &idx, const std::string &dir, const std::string &rel) {
	const std::string full = joinLower(dir, rel);
	const auto d = idx.files.find(dirName(full));
	if (d == idx.files.end())
		return -1;
	const auto f = d->second.find(baseName(full));
	return f == d->second.end() ? -1 : (int64_t)f->second;
}

size_t depthOf(const std::string &dir) {
	return dir.empty() ? 0 : 1 + std::count(dir.begin(), dir.end(), '/');
}

/** Distinctive file name -> engine (names that only one engine's detection uses). */
const std::map<std::string, std::string> &distinctiveNames() {
	static std::map<std::string, std::string> names;
	if (names.empty()) {
		std::map<std::string, std::set<std::string>> engines;
		for (size_t i = 0; i < kNumGames; i++)
			for (int f = 0; f < kGameDb[i].numFiles; f++)
				engines[kGameDbFiles[kGameDb[i].firstFile + f].name].insert(kGameDb[i].engine);
		static const std::set<std::string> generic = {
			"txt", "exe", "com", "bat", "ico", "pdf", "doc", "cfg", "ini", "inf", "pif", "dll", "hlp", "bmp"
		};
		for (const auto &kv : engines)
			if (kv.second.size() == 1 && kv.first.find('/') == std::string::npos && !generic.count(extension(kv.first)) &&
				kv.first.size() > 2)
				names[kv.first] = *kv.second.begin();
	}
	return names;
}

/** How many file names distinctive of an engine a folder holds. */
int distinctiveCount(const DirIndex &idx, const std::string &dir, const std::string &engine) {
	const auto d = idx.files.find(dir);
	if (d == idx.files.end())
		return 0;
	const auto &names = distinctiveNames();
	int n = 0;
	for (const auto &f : d->second) {
		const auto it = names.find(f.first);
		if (it != names.end() && it->second == engine)
			n++;
	}
	return n;
}

std::string reasonForEngine(const std::string &engine) {
	for (size_t i = 0; i < kNumGames; i++)
		if (engine == kGameDb[i].engine && kGameDb[i].unsupported[0])
			return kGameDb[i].unsupported;
	return std::string();
}

void fill(GameMatch &m, const GameDbEntry &e, const DirIndex &idx, const std::string &dir) {
	m.engine = e.engine;
	m.gameId = e.gameId;
	m.title = e.title;
	m.platform = e.platform;
	m.executable = e.executable;
	m.demo = e.demo;
	m.root = idx.realDir.count(dir) ? idx.realDir.at(dir) : dir;
	m.exact = true;
}

} // namespace

std::string executableForEngine(const std::string &engine) {
	for (const GameDbEngine &e : kGameDbEngines)
		if (engine == e.engine)
			return e.executable;
	return std::string();
}

std::set<std::string> detectionFileNames(const std::string &engine) {
	std::set<std::string> out;
	for (size_t i = 0; i < kNumGames; i++)
		if (engine == kGameDb[i].engine)
			for (int f = 0; f < kGameDb[i].numFiles; f++)
				out.insert(baseName(kGameDbFiles[kGameDb[i].firstFile + f].name));
	return out;
}

std::vector<std::string> engineDataFiles(const std::string &engine) {
	static const std::map<std::string, std::vector<std::string>> data = {
		{ "access", { "access.dat" } }, { "drascula", { "drascula.dat" } }, { "hugo", { "hugo.dat" } },
		{ "kyra", { "kyra.dat" } }, { "lure", { "lure.dat" } }, { "queen", { "queen.tbl" } },
		{ "sky", { "sky.cpt" } }, { "teenagent", { "teenagent.dat" } },
	};
	const auto it = data.find(engine);
	return it == data.end() ? std::vector<std::string>() : it->second;
}

bool findGame(const std::vector<SourceEntry> &entries, GameMatch &match) {
	const DirIndex idx = buildIndex(entries);

	// 1. Known variants: every file of the entry present, with its size when given
	struct Candidate {
		size_t entry;
		std::string dir;
		int score;
	};
	std::vector<Candidate> found;
	for (size_t i = 0; i < kNumGames; i++) {
		const GameDbEntry &e = kGameDb[i];
		const std::string first = kGameDbFiles[e.firstFile].name;
		const auto dirs = idx.dirsOf.find(baseName(first));
		if (dirs == idx.dirsOf.end())
			continue;
		// one file without size (Mohawk "outline", Composer "book.ini"...) is too common a name to refuse a game for
		const bool weak = e.numFiles < 2 && kGameDbFiles[e.firstFile].size < 0;
		if (weak && e.unsupported[0])
			continue;
		std::set<std::string> tried;
		for (const std::string &d : dirs->second) {
			// the folder of the game, when the first file is in a subfolder of it
			std::string base = d;
			const std::string sub = dirName(first);
			if (!sub.empty()) {
				if (d == sub)
					base.clear();
				else if (d.size() > sub.size() && d.compare(d.size() - sub.size() - 1, std::string::npos, "/" + sub) == 0)
					base = d.substr(0, d.size() - sub.size() - 1);
				else
					continue;
			}
			if (!tried.insert(base).second)
				continue;
			int score = 0;
			bool ok = true;
			for (int f = 0; f < e.numFiles && ok; f++) {
				const GameDbFile &gf = kGameDbFiles[e.firstFile + f];
				const int64_t size = lookup(idx, base, gf.name);
				if (size < 0 || (gf.size >= 0 && size != gf.size))
					ok = false;
				else
					score += gf.size >= 0 ? 11 : 10;	// a matching size is worth a little more
			}
			if (ok)
				found.push_back(Candidate{ i, base, score });
		}
	}
	if (!found.empty()) {
		// the most specific match; then the shallowest folder; then a supported variant
		std::stable_sort(found.begin(), found.end(), [](const Candidate &a, const Candidate &b) {
			if (a.score != b.score)
				return a.score > b.score;
			if (depthOf(a.dir) != depthOf(b.dir))
				return depthOf(a.dir) < depthOf(b.dir);
			return !kGameDb[a.entry].unsupported[0] && kGameDb[b.entry].unsupported[0];
		});
		// equal matches of different engines (the Scalpel demo also holds the logo tsage plays):
		// the engine with more of its own file names in the folder
		const std::string topDir = found.front().dir;
		const int topScore = found.front().score;
		size_t pick = 0;
		int pickNames = -1;
		std::map<std::string, int> namesOf;
		for (size_t k = 0; k < found.size() && found[k].score == topScore && found[k].dir == topDir; k++) {
			const std::string eng = kGameDb[found[k].entry].engine;
			if (!namesOf.count(eng))
				namesOf[eng] = distinctiveCount(idx, topDir, eng);
			if (namesOf[eng] > pickNames) {
				pickNames = namesOf[eng];
				pick = k;
			}
		}
		const Candidate &best = found[pick];
		const GameDbEntry &e = kGameDb[best.entry];
		if (e.unsupported[0])
			throw Error(std::string(e.title) + " (" + e.platform + ") non funziona con ScummVM per Amiga AGA: " +
						e.unsupported + ".");
		fill(match, e, idx, best.dir);
		match.weak = best.score <= 10;	// one file, without size
		// several games of the engine share the best score (e.g. AGI "logdir" without size): only the engine is sure
		for (size_t k = 0; k < found.size() && found[k].score == topScore && found[k].dir == topDir; k++) {
			const GameDbEntry &o = kGameDb[found[k].entry];
			if (std::string(o.engine) == e.engine && std::string(o.gameId) != e.gameId) {
				match.gameId.clear();
				match.title.clear();
				match.exact = false;
				break;
			}
		}
		return true;
	}

	// 2. Engines without detection tables
	for (const auto &kv : idx.files) {
		if (kv.second.count("sky.dnr") && kv.second.count("sky.dsk")) {
			match = GameMatch();
			match.engine = "sky";
			match.gameId = "sky";
			match.title = "Beneath a Steel Sky";
			match.executable = executableForEngine("sky");
			match.root = idx.realDir.at(kv.first);
			match.exact = true;
			return true;
		}
	}

	// 3. Unknown variant: file names that only one engine uses
	const auto &names = distinctiveNames();
	std::string bestEngine, bestDir;
	int bestCount = 0;
	for (const auto &kv : idx.files) {
		std::map<std::string, int> counts;
		for (const auto &f : kv.second) {
			const auto it = names.find(f.first);
			if (it != names.end())
				counts[it->second]++;
		}
		for (const auto &c : counts)
			if (c.second > bestCount || (c.second == bestCount && depthOf(kv.first) < depthOf(bestDir))) {
				bestCount = c.second;
				bestEngine = c.first;
				bestDir = kv.first;
			}
	}
	if (bestCount == 0)
		return false;
	const std::string exe = executableForEngine(bestEngine);
	if (exe.empty() && bestCount < 2)
		return false;	// one file name of an engine the port lacks: more likely an unknown game
	if (exe.empty()) {
		const std::string reason = reasonForEngine(bestEngine);
		throw Error("Questo gioco usa il motore \"" + bestEngine + "\" di ScummVM" + (reason.empty() ? "" : " (" + reason + ")") +
					": non funziona con ScummVM per Amiga AGA.");
	}
	match = GameMatch();
	match.engine = bestEngine;
	match.executable = exe;
	match.root = idx.realDir.at(bestDir);
	match.weak = true;
	return true;
}

} // namespace conv
