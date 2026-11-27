/* ScummVM-AGA Converter - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * scummvm-aga-dist: release files of ScummVM-AGA (used by ../build.sh).
 *
 *   scummvm-aga-dist <ScummVM-AGA folder> <output folder> --version V --installer <Install-ScummVM>
 *                    [--variants variants.txt]
 *
 * Writes
 *   ScummVM-AGA-V.lha               the ScummVM-AGA drawer with Workbench icons,
 *                                   all the executables
 *   ScummVM-AGA-V-diskN.adf         installation floppies of the "base" set
 *                                   (ScummVM, ScummVM-v7, docs, sources): the
 *                                   archive split into parts (ScummVM-AGA.lha.N
 *                                   on the volume ScummVM-AGA-N), the
 *                                   "Install-ScummVM" program and a ReadMe on disk 1
 *   ScummVM-AGA-V-<set>-diskN.adf   one add-on set per other executable of
 *                                   variants.txt (volumes ScummVM-<set>-N,
 *                                   archive ScummVM-<set>.lha.N): the
 *                                   executable and its files in data/, which
 *                                   Install-ScummVM adds to the installed drawer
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
		throw Error("Cannot find " + path);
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
	if (fileExists(joinPath(pkg, "README-AGA.txt")) && keep("README-AGA.txt"))
		data(pre + "README-AGA.txt.info", makeIcon(IconKind::Project, "SYS:Utilities/MultiView"));
	lha.close();
	return total;
}

std::string baseReadme(const std::string &version, int disks, const std::vector<Variant> &addons) {
	std::string extra;
	for (const Variant &v : addons)
		extra += "  " + v.exe + std::string(v.exe.size() < 18 ? 18 - v.exe.size() : 1, ' ') + "ScummVM-AGA-" + version + "-" + v.set + "-ADF.zip\n";
	return "ScummVM-AGA " + version + " - installation floppies (" + std::to_string(disks) + ")\n"
		"=====================================================\n"
		"\n"
		"Installing on the hard disk of an Amiga 1200:\n"
		"\n"
		"1. Boot the Workbench from the hard disk.\n"
		"2. Insert disk 1 (ScummVM-AGA-1) and open the \"Install-ScummVM\" icon.\n"
		"3. Choose the drawer in which to create the \"ScummVM-AGA\" drawer\n"
		"   (for example Work:). About 9 MB of free space are needed.\n"
		"4. When AmigaDOS asks for the volume ScummVM-AGA-2, ScummVM-AGA-3, ...\n"
		"   insert the disk with that number.\n"
		"5. At the end the installer offers to add to S:User-Startup\n"
		"     Assign ScummVM: <ScummVM-AGA drawer>\n"
		"   which the \"Play\" icons of the games prepared with the\n"
		"   ScummVM-AGA Converter (LHA archives) and the add-on floppies need.\n"
		"   The Converter's HDF disks do not need it.\n"
		"\n"
		"The ScummVM-AGA drawer contains ScummVM (SCUMM v0-v6 games),\n"
		"ScummVM-v7 (also Full Throttle and The Dig), README-AGA.txt with the\n"
		"complete instructions, and the sources (Source).\n"
		"\n"
		"The other games have an executable of their own, with add-on floppies\n"
		"to install after these ones (same Install-ScummVM program):\n" +
		extra +
		"\n"
		"Requirements: AGA Amiga with a 68020 or better, 8 MB of Fast RAM,\n"
		"Kickstart and Workbench 3.1 or later.\n"
		"\n"
		"From the Shell, without windows:\n"
		"  ScummVM-AGA-1:Install-ScummVM DEST Work: ASSIGN\n"
		"\n"
		"Without the installer: the files ScummVM-AGA.lha.1, .2, ... of the\n"
		"floppies, joined in order, are an ordinary LHA archive:\n"
		"  Join ScummVM-AGA-1:ScummVM-AGA.lha.1 ScummVM-AGA-2:ScummVM-AGA.lha.2 ...\n"
		"       AS Work:ScummVM-AGA.lha\n"
		"  LhA x Work:ScummVM-AGA.lha Work:\n"
		"\n"
		"The .adf images can be written to 880 KB DD floppies with an Amiga\n"
		"(for example ADF-Blitter, DiskMaster, transdisk) or used directly in\n"
		"an emulator or with a Gotek.\n"
		"\n"
		"ScummVM is free software (GNU GPL v3 or later). Unofficial port, not\n"
		"distributed or supported by the ScummVM team.\n";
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
	return "ScummVM-AGA " + version + " - " + v.exe + ": add-on floppies (" + std::to_string(disks) + ")\n"
		"=====================================================\n"
		"\n" +
		v.exe + " runs the games of\n" + wrap(v.desc + ".", 72, 2) +
		"\n"
		"These floppies add " + v.exe + " to ScummVM-AGA, which must already\n"
		"be installed on the hard disk (floppies ScummVM-AGA-1, ...).\n"
		"\n"
		"1. Boot the Workbench from the hard disk.\n"
		"2. Insert disk 1 (" + vol + "1) and open the \"Install-ScummVM\" icon.\n"
		"3. The installer finds the ScummVM-AGA drawer through the Assign\n"
		"   ScummVM: (or asks for it) and adds " + v.exe + " to it (" + mb(unpacked) + " MB).\n"
		"4. When AmigaDOS asks for the volume " + vol + "2, ...\n"
		"   insert the disk with that number.\n"
		"\n"
		"Then " + v.exe + " starts from its icon in the ScummVM-AGA drawer,\n"
		"or from the \"Play\" icon of the games prepared by the Converter.\n"
		"\n"
		"From the Shell, without windows:\n"
		"  " + vol + "1:Install-ScummVM DEST ScummVM:\n"
		"\n"
		"Without the installer: the files ScummVM-" + v.set + ".lha.1, .2, ... of\n"
		"the floppies, joined in order, are an ordinary LHA archive to unpack\n"
		"into the ScummVM-AGA drawer:\n"
		"  Join " + vol + "1:ScummVM-" + v.set + ".lha.1 ... AS RAM:x.lha\n"
		"  LhA x RAM:x.lha ScummVM:\n"
		"\n"
		"ScummVM is free software (GNU GPL v3 or later). Unofficial port, not\n"
		"distributed or supported by the ScummVM team.\n";
}

struct DiskSet {
	std::string volume;		// "ScummVM-AGA-" (number appended)
	std::string archive;	// name of the parts without ".N"
	std::string folder;		// drawer created by Install-ScummVM ("" for add-ons)
	std::string adfBase;	// "ScummVM-AGA-V" or "ScummVM-AGA-V-Sierra"
	std::string name;		// add-ons: the executable
	bool addon = false;
};

/** Splits an archive over floppies: each disk takes as much as fits. */
void writeDisks(const DiskSet &ds, const Bytes &archive, uint64_t unpacked, const std::string &version,
				const Bytes &installer, const std::function<std::string(int)> &readme, const std::string &out,
				const Reporter &rep) {
	const Bytes diskIcon = makeIcon(IconKind::Disk);
	auto firstDisk = [&](FfsImage &img, int disks) {
		img.addData("disk.info", diskIcon);
		img.addData("Install-ScummVM", installer);
		img.addData("Install-ScummVM.info", makeIcon(IconKind::Tool));
		img.addData("ReadMe", text(readme(disks)));
		img.addData("ReadMe.info", makeIcon(IconKind::Project, "SYS:Utilities/MultiView"));
		std::string cfg = format("version=%s\ndisks=%d\nvolume=%s\narchive=%s\ndrawer=%s\nbytes=%llu\n",
								 version.c_str(), disks, ds.volume.c_str(), ds.archive.c_str(), ds.folder.c_str(),
								 (unsigned long long)unpacked);
		if (ds.addon)
			cfg += "addon=1\nname=" + ds.name + "\n";
		img.addData("Install-ScummVM.cfg", text(cfg));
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
			throw Error("Disk 1 has no room for the archive.");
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
		const std::string adf = joinPath(out, ds.adfBase + "-disk" + std::to_string(d) + ".adf");
		img.writeAdf(adf, rep);
		printf("%s: volume %s, %zu bytes of the archive\n", adf.c_str(), volume.c_str(), parts[d - 1]);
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
		fprintf(stderr, "Usage: %s <ScummVM-AGA folder> <output folder> --version V --installer <Install-ScummVM> "
				"[--variants variants.txt]\n", argv[0]);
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
				throw Error("Missing " + joinPath(pkg, v.exe));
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
		const Bytes installerExe = readWholeFile(installer);

		// 1. Complete archive
		const std::string lhaPath = joinPath(out, base + ".lha");
		const uint64_t unpackedAll = writeArchive(pkg, lhaPath, kFolder, [](const std::string &) { return true; }, exes, rep);
		printf("%s: %llu bytes (%llu unpacked)\n", lhaPath.c_str(), (unsigned long long)fileSize(lhaPath),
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
			writeDisks(ds, archive, unpacked, version, installerExe,
					   [&](int disks) { return baseReadme(version, disks, addons); }, out, rep);
		}

		// 3. One add-on set per other executable, unpacked into the ScummVM-AGA drawer
		for (const Variant &v : addons) {
			std::set<std::string> mine = { v.exe };
			for (const std::string &d : v.data)
				mine.insert("data/" + d);
			for (const std::string &f : mine)
				if (!fileExists(joinPath(pkg, f)))
					throw Error("Missing " + joinPath(pkg, f));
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
			writeDisks(ds, archive, unpacked, version, installerExe,
					   [&](int disks) { return addonReadme(version, disks, v, unpacked); }, out, rep);
		}
		return 0;
	} catch (const std::exception &e) {
		fprintf(stderr, "ERROR: %s\n", e.what());
		return 1;
	}
}
