/* ScummVM-AGA Convertitore - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Command line version (also used by the tests).
 */

#include "convert.h"
#include "payload.h"

#include <cstdio>
#include <cstring>

int main(int argc, char **argv) {
	conv::Options opt;
	std::string payloadFile;
	std::vector<std::string> pos;
	for (int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		if (a == "--name" && i + 1 < argc)
			opt.gameName = argv[++i];
		else if (a == "--no-lha")
			opt.makeLha = false;
		else if (a == "--no-hdf")
			opt.makeHdf = false;
		else if (a == "--detect")
			opt.detectOnly = true;
		else if (a == "--payload" && i + 1 < argc)
			payloadFile = argv[++i];
		else
			pos.push_back(a);
	}
	if (opt.detectOnly && pos.size() == 1)
		pos.push_back(".");
	if (pos.size() != 2) {
		fprintf(stderr,
				"ScummVM-AGA Convertitore: prepara un gioco di avventura per ScummVM su Amiga 1200.\n"
				"Uso: %s <gioco.zip|cartella> <cartella di uscita> [--name NOME] [--no-lha] [--no-hdf]\n"
				"     %s <gioco.zip|cartella> --detect   (dice solo quale gioco e quale eseguibile)\n", argv[0], argv[0]);
		return 2;
	}
	opt.input = pos[0];
	opt.outputDir = pos[1];
	conv::Bytes payload;
	if (!payloadFile.empty()) {
		payload = conv::readWholeFile(payloadFile);
		opt.payload = payload.data();
		opt.payloadSize = payload.size();
	} else {
		opt.payload = conv::payloadData();
		opt.payloadSize = conv::payloadSize();
	}

	conv::Reporter rep;
	rep.log = [](const std::string &s) { printf("%s\n", s.c_str()); fflush(stdout); };
	int lastPct = -1;
	rep.progress = [&](double f, const std::string &) {
		const int p = (int)(f * 100);
		if (p / 10 != lastPct / 10) {
			lastPct = p;
			fprintf(stderr, "[%3d%%]\n", p);
		}
	};
	try {
		const conv::Result r = conv::convertGame(opt, rep);
		if (opt.detectOnly) {
			printf("DETECT\t%s\t%s\t%s\t%s\n", r.engine.c_str(), r.executable.c_str(), r.title.c_str(), r.root.c_str());
			return 0;
		}
		for (const std::string &w : r.warnings)
			printf("ATTENZIONE: %s\n", w.c_str());
		printf("OK: %s (%s)\n", conv::latin1ToUtf8(r.gameName).c_str(), r.executable.c_str());
		return 0;
	} catch (const std::exception &e) {
		fprintf(stderr, "ERRORE: %s\n", e.what());
		return 1;
	}
}
