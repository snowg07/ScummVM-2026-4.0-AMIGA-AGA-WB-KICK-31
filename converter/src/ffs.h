/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_FFS_H
#define CONV_FFS_H

#include "util.h"

#include <map>
#include <memory>
#include <utility>

namespace conv {

/*
 * One FFS volume ("DOS\1", 512-byte blocks): a bare .hdf without RDB, or an .adf.
 * WinUAE / Amiga Forever mount such hardfiles with their default geometry
 * (32 sectors, 1 surface, 2 reserved blocks).
 * As in the RKM and the ADF FAQ: root in the middle, bitmap + extension blocks,
 * 72 pointers per header/extension block, raw data blocks (no OFS headers),
 * non-international hash.
 */
class FfsImage {
public:
	explicit FfsImage(const std::string &volumeName);

	// Latin-1 paths, '/' separated, missing parents are created
	void addDirectory(const std::string &path);
	void addFile(const std::string &path, const std::string &sourceFile);
	void addData(const std::string &path, const Bytes &data);

	// leaves at least 'freeBytes' free
	void write(const std::string &hdfPath, uint64_t freeBytes, const Reporter &rep);

	uint64_t estimateSize(uint64_t freeBytes) const;

	// 880 KB floppy: 1760 blocks, root at 880, not bootable. Throws if it doesn't fit.
	void writeAdf(const std::string &adfPath, const Reporter &rep);

	// biggest file that still fits in the root of the .adf
	uint64_t adfRoomForFile() const;

private:
	struct Node {
		std::string name;
		bool isDir = false;
		Node *parent = nullptr;
		std::vector<std::unique_ptr<Node>> children;
		std::string sourceFile;	// files: on disk...
		Bytes data;				// ...or in memory
		uint64_t size = 0;
		// set by writeImage()
		uint32_t header = 0;
		std::vector<uint32_t> extBlocks;
		std::vector<std::pair<uint32_t, uint32_t>> extents;	// data: (first block, count)
		uint32_t dataBlocks = 0;
		uint32_t dataBlock(uint32_t i) const;					// block number of data block i
	};
	Node *findOrMakeDir(const std::string &path);
	Node *addNode(const std::string &path, bool isDir);
	uint64_t usedBlocks() const;
	void writeImage(const std::string &path, uint64_t totalBlocks, bool canGrow, const Reporter &rep);
	void countBlocks(const Node *n, uint64_t &blocks) const;

	std::string _volume;
	Node _root;
	DateTime _time;
};

// hash table slot of a name (non-international)
uint32_t ffsHash(const std::string &latin1Name);

} // namespace conv

#endif
