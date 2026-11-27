/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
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

/**
 * Builds a hardfile (.hdf) or a floppy disk image (.adf) holding one Amiga Fast File System volume
 * ("DOS\1", 512-byte blocks), without a Rigid Disk Block: WinUAE and
 * Amiga Forever mount it with their default geometry for such files
 * (32 sectors, 1 surface, 2 reserved blocks, 512 bytes per block).
 *
 * Structures as described in the Amiga ROM Kernel Manuals and the ADF FAQ:
 * root block in the middle, bitmap blocks (+ extension blocks), file
 * header and extension blocks with 72 data block pointers each, raw FFS
 * data blocks, 72-entry hash tables with the non-international hash.
 */
class FfsImage {
public:
	explicit FfsImage(const std::string &volumeName);

	/** Paths are ISO-8859-1, '/' separated; parent directories are created. */
	void addDirectory(const std::string &path);
	void addFile(const std::string &path, const std::string &sourceFile);
	void addData(const std::string &path, const Bytes &data);

	/** Writes the image with at least 'freeBytes' of free space. */
	void write(const std::string &hdfPath, uint64_t freeBytes, const Reporter &rep);

	/** Size the image will have (for messages). */
	uint64_t estimateSize(uint64_t freeBytes) const;

	/**
	 * Writes an 880 KB floppy disk image (.adf, 1760 blocks, root block 880,
	 * not bootable); throws if the files do not fit.
	 */
	void writeAdf(const std::string &adfPath, const Reporter &rep);

	/** Largest file that can still be added to the root of an .adf. */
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
		// layout
		uint32_t header = 0;
		std::vector<uint32_t> extBlocks;
		std::vector<std::pair<uint32_t, uint32_t>> extents;	// data: (first block, count)
		uint32_t dataBlocks = 0;
		uint32_t dataBlock(uint32_t i) const;					// block of the i-th data block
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

/** Hash of a name in a directory block (non-international FFS). */
uint32_t ffsHash(const std::string &latin1Name);

} // namespace conv

#endif
