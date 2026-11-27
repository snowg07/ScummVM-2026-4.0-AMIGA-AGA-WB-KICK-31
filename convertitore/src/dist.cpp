/* ScummVM-AGA Convertitore - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * scummvm-aga-dist: release files of ScummVM-AGA (used by ../build.sh).
 *
 *   scummvm-aga-dist <ScummVM-AGA folder> <output folder> --version V --installer <Installa>
 *                    [--variants varianti.txt]
 *
 * Writes
 *   ScummVM-AGA-V.lha               the ScummVM-AGA drawer with Workbench icons,
 *                                   all the executables
 *   ScummVM-AGA-V-discoN.adf        installation floppies of the "base" set
 *                                   (ScummVM, ScummVM-v7, docs, sources): the
 *                                   archive split into parts (ScummVM-AGA.lha.N
 *                                   on the volume ScummVM-AGA-N), the "Installa"
 *                                   program and a LEGGIMI on disk 1
 *   ScummVM-AGA-V-<set>-discoN.adf  one add-on set per other executable of
 *                                   varianti.txt (volumes ScummVM-<set>-N,
 *                                   archive ScummVM-<set>.lha.N): the
 *                                   executable and its files in data/, which
 *                                   Installa adds to the installed drawer
 */

#include "ffs.h"
#include "icon.h"
#include "lha.h"
#include "util.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>

using namespace conv;

namespace {

const char *kFolder = "ScummVM-AGA";

struct Variant {
	std::string exe, set, desc;
	std::vector<std::string> data;	// files in data/
};

std::vector<Variant> readVariants(const std::string &path) {
	std::vector<Variant> out;
	std::ifstream in(path);
	if (!in)
		throw Error("Non trovo " + path);
	std::string line;
	while (std::getline(in, line)) {
		std::istringstream ls(line);
		std::string dir, engines, data;
		Variant v;
		if (!(ls >> dir) || dir[0] == '#' || !(ls >> v.exe >> v.set >> engines >> data))
			continue;
		std::getline(ls, v.desc);
		v.desc.erase(0, v.desc.find_first_not_of(" \t"));
		if (data != "-") {
			size_t p = 0;
			while (p <= data.size()) {
				size_t c = data.find(',', p);
				if (c == std::string::npos)
					c = data.size();
				if (c > p)
					v.data.push_back(data.substr(p, c - p));
				p = c + 1;
			}
		}
		out.push_back(v);
	}
	return out;
}

Bytes text(const std::string &utf8) {
	std::string s = toLatin1(utf8, true);
	return Bytes(s.begin(), s.end());
}

std::string mb(uint64_t bytes) {
	return format("%.1f", bytes / 1048576.0);
}

/**
 * LHA archive of the files of 'pkg' accepted by 'keep' (relative paths), with
 * icons for the executables in 'exes', under the folder 'folder' ("" = at the
 * top). Returns the bytes unpacked.
 */
uint64_t writeArchive(const std::string &pkg, const std::string &lhaPath, const std::string &folder,
					  const std::function<bool(const std::string &)> &keep, const std::vector<std::string> &exes,
					  const Reporter &rep) {
	const std::string pre = folder.empty() ? std::string() : folder + "/";
	LhaWriter lha(lhaPath);
	uint64_t total = 0;
	auto data = [&](const std::string &path, const Bytes &b) {
		lha.addData(path, b);
		total += b.size();
	};
	if (!folder.empty()) {
		data(folder + ".info", makeIcon(IconKind::Drawer));
		lha.addDirectory(folder);
	}
	bool haveSaves = false;
	for (const std::string &rel : listTree(pkg)) {
		const std::string a = toLatin1(rel, true);
		if (rel.back() == '/') {
			// a drawer only if something in it is kept (or it is saves/ of the base)
			const std::string dir = a.substr(0, a.size() - 1);
			bool any = (dir == "saves" && keep("saves/"));
			for (const std::string &r2 : listTree(joinPath(pkg, rel)))
				if (r2.back() != '/' && keep(rel + r2))
					any = true;
			if (any) {
				lha.addDirectory(pre + dir);
				if (dir == "saves")
					haveSaves = true;
			}
			continue;
		}
		if (endsWithNoCase(rel, ".info") || !keep(rel))
			continue;	// icons are made here
		lha.addFile(pre + a, joinPath(pkg, rel), rep);
		total += fileSize(joinPath(pkg, rel));
	}
	if (!haveSaves && keep("saves/"))
		lha.addDirectory(pre + "saves");
	for (const std::string &exe : exes)
		if (fileExists(joinPath(pkg, exe)) && keep(exe))
			data(pre + exe + ".info", makeIcon(IconKind::Tool));
	if (fileExists(joinPath(pkg, "LEGGIMI.txt")) && keep("LEGGIMI.txt"))
		data(pre + "LEGGIMI.txt.info", makeIcon(IconKind::Project, "SYS:Utilities/MultiView"));
	lha.close();
	return total;
}

std::string baseReadme(const std::string &version, int disks, const std::vector<Variant> &addons) {
	std::string extra;
	for (const Variant &v : addons)
		extra += "  " + v.exe + std::string(v.exe.size() < 18 ? 18 - v.exe.size() : 1, ' ') + "ScummVM-AGA-" + version + "-" + v.set + "-ADF.zip\n";
	return "ScummVM-AGA " + version + " - dischetti di installazione (" + std::to_string(disks) + ")\n"
		"=====================================================\n"
		"\n"
		"Installazione sul disco rigido dell'Amiga 1200:\n"
		"\n"
		"1. Avvia il Workbench dal disco rigido.\n"
		"2. Inserisci il dischetto 1 (ScummVM-AGA-1) e apri l'icona \"Installa\".\n"
		"3. Scegli il cassetto in cui creare il cassetto \"ScummVM-AGA\"\n"
		"   (per esempio Work:). Servono circa 9 MB liberi.\n"
		"4. Quando AmigaDOS chiede il volume ScummVM-AGA-2, ScummVM-AGA-3, ...\n"
		"   inserisci il dischetto con quel numero.\n"
		"5. Alla fine l'installatore propone di aggiungere a S:User-Startup\n"
		"     Assign ScummVM: <cassetto ScummVM-AGA>\n"
		"   che serve alle icone \"Gioca\" dei giochi preparati con il\n"
		"   Convertitore ScummVM-AGA (archivi LHA) e ai dischetti aggiuntivi.\n"
		"   Con i dischi HDF del convertitore non serve.\n"
		"\n"
		"Il cassetto ScummVM-AGA contiene ScummVM (giochi SCUMM v0-v6),\n"
		"ScummVM-v7 (anche Full Throttle e The Dig), LEGGIMI.txt con le\n"
		"istruzioni complete e i sorgenti (Sorgenti).\n"
		"\n"
		"Gli altri giochi hanno un eseguibile a parte, con i suoi dischetti\n"
		"aggiuntivi da installare dopo questi (stesso programma Installa):\n" +
		extra +
		"\n"
		"Requisiti: Amiga AGA con 68020 o superiore, 8 MB di Fast RAM,\n"
		"Kickstart e Workbench 3.1 o superiori.\n"
		"\n"
		"Da Shell, senza finestre:\n"
		"  ScummVM-AGA-1:Installa DEST Work: ASSIGN\n"
		"\n"
		"Senza l'installatore: i file ScummVM-AGA.lha.1, .2, ... dei dischetti,\n"
		"uniti in ordine, sono un normale archivio LHA:\n"
		"  Join ScummVM-AGA-1:ScummVM-AGA.lha.1 ScummVM-AGA-2:ScummVM-AGA.lha.2 ...\n"
		"       AS Work:ScummVM-AGA.lha\n"
		"  LhA x Work:ScummVM-AGA.lha Work:\n"
		"\n"
		"Le immagini .adf si possono scrivere su dischetti DD da 880 KB con\n"
		"un Amiga (per esempio ADF-Blitter, DiskMaster, transdisk) o usare\n"
		"direttamente in un emulatore o con un Gotek.\n"
		"\n"
		"ScummVM è software libero (GNU GPL v3 o successiva). Port non\n"
		"ufficiale, non distribuito né supportato dal team di ScummVM.\n";
}

/** Text wrapped at 'width' columns, each line indented by 'indent' spaces. */
std::string wrap(const std::string &s, size_t width, size_t indent) {
	std::string out, line;
	std::istringstream words(s);
	std::string w;
	while (words >> w) {
		if (!line.empty() && indent + line.size() + 1 + w.size() > width) {
			out += std::string(indent, ' ') + line + "\n";
			line.clear();
		}
		line += (line.empty() ? "" : " ") + w;
	}
	if (!line.empty())
		out += std::string(indent, ' ') + line + "\n";
	return out;
}

std::string addonReadme(const std::string &version, int disks, const Variant &v, uint64_t unpacked) {
	const std::string vol = "ScummVM-" + v.set + "-";
	return "ScummVM-AGA " + version + " - " + v.exe + ": dischetti aggiuntivi (" + std::to_string(disks) + ")\n"
		"=====================================================\n"
		"\n" +
		v.exe + " fa girare i giochi di\n" + wrap(v.desc + ".", 72, 2) +
		"\n"
		"Questi dischetti aggiungono " + v.exe + " a ScummVM-AGA, che deve essere\n"
		"già installato sul disco rigido (dischetti ScummVM-AGA-1, ...).\n"
		"\n"
		"1. Avvia il Workbench dal disco rigido.\n"
		"2. Inserisci il dischetto 1 (" + vol + "1) e apri l'icona \"Installa\".\n"
		"3. L'installatore trova il cassetto di ScummVM-AGA dall'Assign\n"
		"   ScummVM: (o te lo chiede) e vi aggiunge " + v.exe + " (" + mb(unpacked) + " MB).\n"
		"4. Quando AmigaDOS chiede il volume " + vol + "2, ...\n"
		"   inserisci il dischetto con quel numero.\n"
		"\n"
		"Poi " + v.exe + " si avvia dalla sua icona nel cassetto ScummVM-AGA,\n"
		"oppure dall'icona \"Gioca\" dei giochi preparati dal Convertitore.\n"
		"\n"
		"Da Shell, senza finestre:\n"
		"  " + vol + "1:Installa DEST ScummVM:\n"
		"\n"
		"Senza l'installatore: i file ScummVM-" + v.set + ".lha.1, .2, ... dei\n"
		"dischetti, uniti in ordine, sono un normale archivio LHA da\n"
		"scompattare nel cassetto ScummVM-AGA:\n"
		"  Join " + vol + "1:ScummVM-" + v.set + ".lha.1 ... AS RAM:x.lha\n"
		"  LhA x RAM:x.lha ScummVM:\n"
		"\n"
		"ScummVM è software libero (GNU GPL v3 o successiva). Port non\n"
		"ufficiale, non distribuito né supportato dal team di ScummVM.\n";
}

struct DiskSet {
	std::string volume;		// "ScummVM-AGA-" (number appended)
	std::string archive;	// name of the parts without ".N"
	std::string folder;		// drawer created by Installa ("" for add-ons)
	std::string adfBase;	// "ScummVM-AGA-V" or "ScummVM-AGA-V-Sierra"
	std::string name;		// add-ons: the executable
	bool addon = false;
};

/** Splits an archive over floppies: each disk takes as much as fits. */
void writeDisks(const DiskSet &ds, const Bytes &archive, uint64_t unpacked, const std::string &version,
				const Bytes &installa, const std::function<std::string(int)> &readme, const std::string &out,
				const Reporter &rep) {
	const Bytes diskIcon = makeIcon(IconKind::Disk);
	auto firstDisk = [&](FfsImage &img, int disks) {
		img.addData("disk.info", diskIcon);
		img.addData("Installa", installa);
		img.addData("Installa.info", makeIcon(IconKind::Tool));
		img.addData("LEGGIMI", text(readme(disks)));
		img.addData("LEGGIMI.info", makeIcon(IconKind::Project, "SYS:Utilities/MultiView"));
		std::string cfg = format("versione=%s\ndischi=%d\nvolume=%s\narchivio=%s\ncartella=%s\nbyte=%llu\n",
								 version.c_str(), disks, ds.volume.c_str(), ds.archive.c_str(), ds.folder.c_str(),
								 (unsigned long long)unpacked);
		if (ds.addon)
			cfg += "aggiunta=1\nnome=" + ds.name + "\n";
		img.addData("Installa.cfg", text(cfg));
	};
	// the number of disks does not change the size of disk 1's small files
	std::vector<size_t> parts;
	size_t pos = 0;
	while (pos < archive.size()) {
		FfsImage probe(ds.volume + std::to_string(parts.size() + 1));
		if (parts.empty())
			firstDisk(probe, 99);
		else
			probe.addData("disk.info", diskIcon);
		const size_t room = (size_t)probe.adfRoomForFile();
		if (room < 4096)
			throw Error("Il dischetto 1 non ha spazio per l'archivio.");
		const size_t n = std::min(room, archive.size() - pos);
		parts.push_back(n);
		pos += n;
	}
	const int disks = (int)parts.size();
	pos = 0;
	for (int d = 1; d <= disks; d++) {
		const std::string volume = ds.volume + std::to_string(d);
		FfsImage img(volume);
		if (d == 1)
			firstDisk(img, disks);
		else
			img.addData("disk.info", diskIcon);
		img.addData(ds.archive + "." + std::to_string(d), Bytes(archive.begin() + pos, archive.begin() + pos + parts[d - 1]));
		pos += parts[d - 1];
		const std::string adf = joinPath(out, ds.adfBase + "-disco" + std::to_string(d) + ".adf");
		img.writeAdf(adf, rep);
		printf("%s: volume %s, %zu byte dell'archivio\n", adf.c_str(), volume.c_str(), parts[d - 1]);
	}
}

} // namespace

int main(int argc, char **argv) {
	std::string pkg, out, version, installer, variantsFile;
	for (int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		if (a == "--version" && i + 1 < argc)
			version = argv[++i];
		else if (a == "--installer" && i + 1 < argc)
			installer = argv[++i];
		else if (a == "--variants" && i + 1 < argc)
			variantsFile = argv[++i];
		else if (pkg.empty())
			pkg = a;
		else
			out = a;
	}
	if (pkg.empty() || out.empty() || version.empty() || installer.empty()) {
		fprintf(stderr, "Uso: %s <cartella ScummVM-AGA> <cartella di uscita> --version V --installer <Installa> "
				"[--variants varianti.txt]\n", argv[0]);
		return 2;
	}
	Reporter rep;
	rep.log = [](const std::string &s) { printf("%s\n", s.c_str()); };
	try {
		std::vector<Variant> variants;
		if (!variantsFile.empty())
			variants = readVariants(variantsFile);
		else
			variants = { Variant{ "ScummVM", "base", "", {} }, Variant{ "ScummVM-v7", "base", "", {} } };
		std::vector<std::string> exes;
		std::vector<Variant> addons;
		std::set<std::string> addonFiles;	// files of the add-on sets, not in the base set
		for (const Variant &v : variants) {
			exes.push_back(v.exe);
			if (v.set == "base")
				continue;
			if (!fileExists(joinPath(pkg, v.exe)))
				throw Error("Manca " + joinPath(pkg, v.exe));
			addons.push_back(v);
			addonFiles.insert(v.exe);
			for (const std::string &d : v.data)
				addonFiles.insert("data/" + d);
		}
		// data/ files shared by the base set stay in it
		for (const Variant &v : variants)
			if (v.set == "base")
				for (const std::string &d : v.data)
					addonFiles.erase("data/" + d);

		makeDirs(out);
		const std::string base = std::string("ScummVM-AGA-") + version;
		const Bytes installa = readWholeFile(installer);

		// 1. Complete archive
		const std::string lhaPath = joinPath(out, base + ".lha");
		const uint64_t unpackedAll = writeArchive(pkg, lhaPath, kFolder, [](const std::string &) { return true; }, exes, rep);
		printf("%s: %llu byte (%llu scompattati)\n", lhaPath.c_str(), (unsigned long long)fileSize(lhaPath),
			   (unsigned long long)unpackedAll);

		// 2. Base floppies: everything but the add-on executables and their data
		{
			const std::string tmp = joinPath(out, base + ".base.tmp");
			const uint64_t unpacked = writeArchive(pkg, tmp, kFolder,
				[&](const std::string &rel) { return !addonFiles.count(rel); }, exes, rep);
			const Bytes archive = readWholeFile(tmp);
			removeFile(tmp);
			DiskSet ds;
			ds.volume = "ScummVM-AGA-";
			ds.archive = "ScummVM-AGA.lha";
			ds.folder = kFolder;
			ds.adfBase = base;
			writeDisks(ds, archive, unpacked, version, installa,
					   [&](int disks) { return baseReadme(version, disks, addons); }, out, rep);
		}

		// 3. One add-on set per other executable, unpacked into the ScummVM-AGA drawer
		for (const Variant &v : addons) {
			std::set<std::string> mine = { v.exe };
			for (const std::string &d : v.data)
				mine.insert("data/" + d);
			for (const std::string &f : mine)
				if (!fileExists(joinPath(pkg, f)))
					throw Error("Manca " + joinPath(pkg, f));
			const std::string tmp = joinPath(out, base + "." + v.set + ".tmp");
			const uint64_t unpacked = writeArchive(pkg, tmp, "",
				[&](const std::string &rel) { return mine.count(rel) > 0; }, { v.exe }, rep);
			const Bytes archive = readWholeFile(tmp);
			removeFile(tmp);
			DiskSet ds;
			ds.volume = "ScummVM-" + v.set + "-";
			ds.archive = "ScummVM-" + v.set + ".lha";
			ds.adfBase = base + "-" + v.set;
			ds.name = v.exe;
			ds.addon = true;
			writeDisks(ds, archive, unpacked, version, installa,
					   [&](int disks) { return addonReadme(version, disks, v, unpacked); }, out, rep);
		}
		return 0;
	} catch (const std::exception &e) {
		fprintf(stderr, "ERRORE: %s\n", e.what());
		return 1;
	}
}
