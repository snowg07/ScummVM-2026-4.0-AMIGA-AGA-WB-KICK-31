/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_LHA_H
#define CONV_LHA_H

#include "util.h"

namespace conv {

/**
 * LHA archive writer, readable by LhA on the Amiga.
 *
 * Level 1 headers with an Amiga OS id, directories in extended headers
 * (0xFF separated), "-lh5-" compression (LZSS with an 8 KB window and
 * Huffman coding, as in Haruhiko Okumura's ar002 from which the format
 * comes), or "-lh0-" when a file does not get smaller.
 */
class LhaWriter {
public:
	explicit LhaWriter(const std::string &path);
	~LhaWriter();

	/** Paths are ISO-8859-1, '/' separated, relative to the archive root. */
	void addDirectory(const std::string &path);
	void addFile(const std::string &path, const std::string &sourceFile, const Reporter &rep);
	void addData(const std::string &path, const Bytes &data);
	void close();

private:
	void writeEntry(const std::string &path, const char *method, uint64_t packed, uint64_t original, uint16_t crc, bool isDir);
	File _out;
	std::string _path;
	DateTime _time;
	bool _closed = false;
};

/** lh5 compression of a whole buffer (exposed for the tests). */
Bytes lh5Compress(const uint8_t *data, size_t size);

} // namespace conv

#endif
