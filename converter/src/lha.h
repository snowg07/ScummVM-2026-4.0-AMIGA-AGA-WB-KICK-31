/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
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

/*
 * LHA writer for LhA on the Amiga. Level 1 headers, OS id 'A', directory in
 * extended header 0x02 with 0xFF separators. Data is -lh5- (LZSS, 8 KB
 * window, Huffman, as in ar002) or -lh0- if packing doesn't help.
 */
class LhaWriter {
public:
	explicit LhaWriter(const std::string &path);
	~LhaWriter();

	// Latin-1, '/' separated, relative to the archive root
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

// whole buffer in one go (public for the tests)
Bytes lh5Compress(const uint8_t *data, size_t size);

} // namespace conv

#endif
