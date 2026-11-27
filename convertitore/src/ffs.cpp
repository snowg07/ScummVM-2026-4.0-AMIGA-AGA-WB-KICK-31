/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "ffs.h"

#include <algorithm>
#include <cstring>
#include <functional>

namespace conv {

namespace {

const uint32_t BSIZE = 512;
const uint32_t LONGS = BSIZE / 4;			// 128
const uint32_t HT_SIZE = LONGS - 56;			// 72 hash entries / data pointers
const uint32_t RESERVED = 2;					// boot blocks
const uint32_t CYL = 32;						// sectors * surfaces (WinUAE default geometry)
const uint32_t BM_BITS = (LONGS - 1) * 32;	// 4064 blocks per bitmap block
const uint32_t T_HEADER = 2, T_LIST = 16;
const uint32_t ADF_BLOCKS = 1760;				// 80 cylinders, 2 heads, 11 sectors
const int32_t ST_ROOT = 1, ST_USERDIR = 2, ST_FILE = -3;

struct Block {
	uint32_t l[LONGS];
	Block() { memset(l, 0, sizeof(l)); }
	uint8_t *bytes() { return (uint8_t *)l; }
};

// The image is big endian: blocks are kept as native longs and swapped when written
void putName(Block &b, const std::string &name) {
	uint8_t raw[32] = { 0 };
	const size_t n = std::min<size_t>(name.size(), 30);
	raw[0] = (uint8_t)n;
	memcpy(raw + 1, name.data(), n);
	// byte offset BSIZE - 80, stored big endian
	for (int i = 0; i < 8; i++)
		b.l[(BSIZE - 80) / 4 + i] = rd32be(raw + 4 * i);
}

void putDate(Block &b, uint32_t byteOffset, const DateTime &t) {
	b.l[byteOffset / 4] = t.amigaDays();
	b.l[byteOffset / 4 + 1] = t.amigaMinutes();
	b.l[byteOffset / 4 + 2] = t.amigaTicks();
}

void headerChecksum(Block &b) {
	b.l[5] = 0;
	uint32_t sum = 0;
	for (uint32_t i = 0; i < LONGS; i++)
		sum += b.l[i];
	b.l[5] = (uint32_t)(-(int32_t)sum);
}

void toBigEndian(const Block &b, uint8_t *out) {
	for (uint32_t i = 0; i < LONGS; i++)
		wr32be(out + 4 * i, b.l[i]);
}

} // namespace

uint32_t ffsHash(const std::string &name) {
	uint32_t hash = (uint32_t)name.size();
	for (unsigned char c : name) {
		const unsigned u = (c >= 'a' && c <= 'z') ? c - 32 : c;	// ASCII toupper (not international mode)
		hash = (hash * 13 + u) & 0x7FF;
	}
	return hash % HT_SIZE;
}

FfsImage::FfsImage(const std::string &volumeName) : _volume(amigaName(volumeName)), _time(DateTime::now()) {
	_root.isDir = true;
}

FfsImage::Node *FfsImage::findOrMakeDir(const std::string &path) {
	Node *cur = &_root;
	size_t pos = 0;
	while (pos < path.size()) {
		size_t slash = path.find('/', pos);
		if (slash == std::string::npos)
			slash = path.size();
		const std::string part = path.substr(pos, slash - pos);
		pos = slash + 1;
		if (part.empty())
			continue;
		Node *found = nullptr;
		for (auto &c : cur->children)
			if (toLower(c->name) == toLower(part))
				found = c.get();
		if (!found) {
			std::unique_ptr<Node> n(new Node);
			n->name = amigaName(part);
			n->isDir = true;
			n->parent = cur;
			found = n.get();
			cur->children.push_back(std::move(n));
		} else if (!found->isDir) {
			throw Error("Nel disco HDF esiste già un file con il nome della cartella " + path);
		}
		cur = found;
	}
	return cur;
}

FfsImage::Node *FfsImage::addNode(const std::string &path, bool isDir) {
	if (isDir)
		return findOrMakeDir(path);
	Node *dir = findOrMakeDir(dirName(path));
	const std::string name = amigaName(baseName(path));
	for (auto &c : dir->children)
		if (toLower(c->name) == toLower(name))
			throw Error("File duplicato nel disco HDF: " + path);
	std::unique_ptr<Node> n(new Node);
	n->name = name;
	n->parent = dir;
	Node *p = n.get();
	dir->children.push_back(std::move(n));
	return p;
}

void FfsImage::addDirectory(const std::string &path) {
	addNode(path, true);
}

void FfsImage::addFile(const std::string &path, const std::string &sourceFile) {
	Node *n = addNode(path, false);
	n->sourceFile = sourceFile;
	n->size = fileSize(sourceFile);
}

void FfsImage::addData(const std::string &path, const Bytes &data) {
	Node *n = addNode(path, false);
	n->data = data;
	n->size = data.size();
}

uint32_t FfsImage::Node::dataBlock(uint32_t i) const {
	for (const auto &e : extents) {
		if (i < e.second)
			return e.first + i;
		i -= e.second;
	}
	return 0;
}

static uint32_t dataBlocksFor(uint64_t size) {
	return (uint32_t)((size + BSIZE - 1) / BSIZE);
}

static uint32_t extBlocksFor(uint32_t dataBlocks) {
	return dataBlocks > HT_SIZE ? (dataBlocks - HT_SIZE + HT_SIZE - 1) / HT_SIZE : 0;
}

void FfsImage::countBlocks(const Node *n, uint64_t &blocks) const {
	for (const auto &c : n->children) {
		blocks += 1;
		if (c->isDir) {
			countBlocks(c.get(), blocks);
		} else {
			const uint32_t d = dataBlocksFor(c->size);
			blocks += d + extBlocksFor(d);
		}
	}
}

uint64_t FfsImage::usedBlocks() const {
	uint64_t b = 0;
	countBlocks(&_root, b);
	return b;
}

static uint32_t bitmapBlocksFor(uint64_t total) {
	return (uint32_t)((total - RESERVED + BM_BITS - 1) / BM_BITS);
}

static uint32_t bitmapExtFor(uint32_t bm) {
	return bm > 25 ? (bm - 25 + (LONGS - 1) - 1) / (LONGS - 1) : 0;
}

uint64_t FfsImage::estimateSize(uint64_t freeBytes) const {
	uint64_t total = RESERVED + 1 + usedBlocks() + (freeBytes + BSIZE - 1) / BSIZE;
	total += bitmapBlocksFor(total + 1024) + bitmapExtFor(bitmapBlocksFor(total + 1024)) + 64;
	return ((total + CYL - 1) / CYL) * CYL * BSIZE;
}

void FfsImage::write(const std::string &hdfPath, uint64_t freeBytes, const Reporter &rep) {
	const uint64_t total = estimateSize(freeBytes) / BSIZE;
	if (total > 0x7FFFFFFFull / BSIZE * 4)
		throw Error("Il gioco è troppo grande per un disco HDF FFS (oltre 2 GB).");
	writeImage(hdfPath, total, true, rep);
}

void FfsImage::writeAdf(const std::string &adfPath, const Reporter &rep) {
	writeImage(adfPath, ADF_BLOCKS, false, rep);
}

uint64_t FfsImage::adfRoomForFile() const {
	// boot blocks, root, one bitmap block, the files, the new file's header
	const uint64_t used = RESERVED + 1 + bitmapBlocksFor(ADF_BLOCKS) + usedBlocks() + 1;
	if (used >= ADF_BLOCKS)
		return 0;
	uint32_t d = (uint32_t)(ADF_BLOCKS - used);
	while (d && d + extBlocksFor(d) > ADF_BLOCKS - used)
		d--;
	return (uint64_t)d * BSIZE;
}

void FfsImage::writeImage(const std::string &hdfPath, uint64_t total, bool canGrow, const Reporter &rep) {
	// ---- layout: sequential allocation around the root area in the middle
	uint32_t root = 0, bmCount = 0, bmExtCount = 0;
	std::vector<Node *> order;
	for (int attempt = 0;; attempt++) {
		root = (uint32_t)((total - 1 + RESERVED) / 2);
		bmCount = bitmapBlocksFor(total);
		bmExtCount = bitmapExtFor(bmCount);
		const uint32_t midEnd = root + 1 + bmCount + bmExtCount;
		uint64_t next = RESERVED;
		bool ok = true;
		// Sequential allocation; data may be split around the root area
		// (needed on floppies, where it sits in the middle of 1760 blocks)
		auto allocRun = [&](uint32_t count, std::vector<std::pair<uint32_t, uint32_t>> &runs) {
			while (count && ok) {
				if (next >= root && next < midEnd)
					next = midEnd;
				const uint64_t limit = next < root ? root : total;
				if (next >= limit) {
					ok = false;
					break;
				}
				const uint32_t n = (uint32_t)std::min<uint64_t>(count, limit - next);
				runs.push_back(std::make_pair((uint32_t)next, n));
				next += n;
				count -= n;
			}
		};
		auto alloc1 = [&]() -> uint32_t {
			std::vector<std::pair<uint32_t, uint32_t>> r;
			allocRun(1, r);
			return r.empty() ? 0 : r[0].first;
		};
		order.clear();
		std::function<void(Node *)> walk = [&](Node *dir) {
			for (auto &c : dir->children) {
				Node *n = c.get();
				order.push_back(n);
				n->header = alloc1();
				if (n->isDir) {
					walk(n);
				} else {
					n->dataBlocks = dataBlocksFor(n->size);
					n->extBlocks.clear();
					n->extents.clear();
					const uint32_t ext = extBlocksFor(n->dataBlocks);
					for (uint32_t i = 0; i < ext; i++)
						n->extBlocks.push_back(alloc1());
					allocRun(n->dataBlocks, n->extents);
				}
			}
		};
		walk(&_root);
		if (ok)
			break;
		if (!canGrow)
			throw Error("I file non entrano nel dischetto.");
		if (attempt > 4)
			throw Error("Impaginazione del disco HDF non riuscita.");
		total = ((total + total / 8 + CYL - 1) / CYL) * CYL;
	}

	// ---- used blocks
	std::vector<bool> used((size_t)total, false);
	for (uint32_t i = 0; i < RESERVED; i++)
		used[i] = true;
	for (uint32_t i = 0; i < 1 + bmCount + bmExtCount; i++)
		used[root + i] = true;
	for (Node *n : order) {
		used[n->header] = true;
		for (uint32_t e : n->extBlocks)
			used[e] = true;
		for (const auto &e : n->extents)
			for (uint32_t i = 0; i < e.second; i++)
				used[e.first + i] = true;
	}

	// ---- metadata blocks
	std::map<uint32_t, Block> meta;
	auto fillDir = [&](Block &b, Node *dir) {
		// hash table with chains (next entry stored in each header)
		std::map<uint32_t, uint32_t> last;	// bucket -> last header in chain
		for (auto &c : dir->children) {
			const uint32_t h = ffsHash(c->name);
			auto it = last.find(h);
			if (it == last.end())
				b.l[6 + h] = c->header;
			else
				meta[it->second].l[LONGS - 4] = c->header;	// hash_chain of the previous one
			last[h] = c->header;
		}
	};
	// headers first (fillDir patches their hash_chain)
	for (Node *n : order) {
		Block &b = meta[n->header];
		b.l[0] = T_HEADER;
		b.l[1] = n->header;
		putDate(b, BSIZE - 92, _time);
		putName(b, n->name);
		b.l[LONGS - 3] = n->parent == &_root ? root : n->parent->header;
		if (n->isDir) {
			b.l[LONGS - 1] = (uint32_t)ST_USERDIR;
		} else {
			b.l[LONGS - 1] = (uint32_t)ST_FILE;
			b.l[(BSIZE - 188) / 4] = (uint32_t)n->size;	// byte_size
			b.l[2] = std::min<uint32_t>(n->dataBlocks, HT_SIZE);	// high_seq
			b.l[4] = n->dataBlocks ? n->dataBlock(0) : 0;
			for (uint32_t i = 0; i < std::min<uint32_t>(n->dataBlocks, HT_SIZE); i++)
				b.l[6 + HT_SIZE - 1 - i] = n->dataBlock(i);
			b.l[LONGS - 2] = n->extBlocks.empty() ? 0 : n->extBlocks[0];
			for (size_t e = 0; e < n->extBlocks.size(); e++) {
				Block &x = meta[n->extBlocks[e]];
				x.l[0] = T_LIST;
				x.l[1] = n->extBlocks[e];
				const uint32_t first = HT_SIZE * (uint32_t)(e + 1);
				const uint32_t count = std::min<uint32_t>(HT_SIZE, n->dataBlocks - first);
				x.l[2] = count;
				for (uint32_t i = 0; i < count; i++)
					x.l[6 + HT_SIZE - 1 - i] = n->dataBlock(first + i);
				x.l[LONGS - 3] = n->header;
				x.l[LONGS - 2] = e + 1 < n->extBlocks.size() ? n->extBlocks[e + 1] : 0;
				x.l[LONGS - 1] = (uint32_t)ST_FILE;
			}
		}
	}
	for (Node *n : order)
		if (n->isDir)
			fillDir(meta[n->header], n);

	Block &rb = meta[root];
	rb.l[0] = T_HEADER;
	rb.l[3] = HT_SIZE;
	fillDir(rb, &_root);
	rb.l[(BSIZE - 200) / 4] = 0xFFFFFFFFu;	// bitmap valid
	std::vector<uint32_t> bmBlocks;
	for (uint32_t i = 0; i < bmCount; i++)
		bmBlocks.push_back(root + 1 + i);
	for (uint32_t i = 0; i < bmCount && i < 25; i++)
		rb.l[(BSIZE - 196) / 4 + i] = bmBlocks[i];
	if (bmExtCount)
		rb.l[(BSIZE - 96) / 4] = root + 1 + bmCount;
	putDate(rb, BSIZE - 92, _time);	// root alteration
	putName(rb, _volume);
	putDate(rb, BSIZE - 40, _time);	// volume alteration
	putDate(rb, BSIZE - 28, _time);	// creation
	rb.l[LONGS - 1] = (uint32_t)ST_ROOT;

	for (uint32_t e = 0; e < bmExtCount; e++) {
		Block &x = meta[root + 1 + bmCount + e];
		for (uint32_t i = 0; i < LONGS - 1; i++) {
			const uint32_t idx = 25 + e * (LONGS - 1) + i;
			if (idx < bmCount)
				x.l[i] = bmBlocks[idx];
		}
		x.l[LONGS - 1] = e + 1 < bmExtCount ? root + 1 + bmCount + e + 1 : 0;
	}
	for (uint32_t i = 0; i < bmCount; i++) {
		Block &x = meta[bmBlocks[i]];
		for (uint32_t j = 0; j < LONGS - 1; j++) {
			uint32_t bits = 0;
			for (uint32_t k = 0; k < 32; k++) {
				const uint64_t blk = RESERVED + (uint64_t)i * BM_BITS + j * 32 + k;
				if (blk < total && !used[(size_t)blk])
					bits |= 1u << k;	// set = free
			}
			x.l[1 + j] = bits;
		}
		uint32_t sum = 0;
		for (uint32_t j = 1; j < LONGS; j++)
			sum += x.l[j];
		x.l[0] = (uint32_t)(-(int32_t)sum);
	}
	// Checksums of the header type blocks (root, directories, files, extensions)
	headerChecksum(meta[root]);
	for (Node *n : order) {
		headerChecksum(meta[n->header]);
		for (uint32_t e : n->extBlocks)
			headerChecksum(meta[e]);
	}
	// Boot block
	Block boot;
	boot.l[0] = 0x444F5301;	// "DOS\1"
	boot.l[2] = root;
	meta[0] = boot;

	// ---- data extents, in block order
	struct Segment {
		uint32_t start, count;
		Node *node;
		uint64_t offset;	// in the file
	};
	std::vector<Segment> segs;
	for (Node *n : order) {
		if (n->isDir)
			continue;
		uint64_t off = 0;
		for (const auto &e : n->extents) {
			segs.push_back(Segment{ e.first, e.second, n, off });
			off += (uint64_t)e.second * BSIZE;
		}
	}
	std::sort(segs.begin(), segs.end(), [](const Segment &a, const Segment &b) { return a.start < b.start; });

	File out(hdfPath, "wb");
	std::vector<uint8_t> zeros(64 * BSIZE, 0);
	uint8_t blockBuf[BSIZE];
	uint64_t b = 0;
	size_t si = 0;
	auto metaIt = meta.begin();
	std::vector<uint8_t> buf(512 * 1024);
	while (b < total) {
		rep.checkCancel();
		if (metaIt != meta.end() && metaIt->first == b) {
			toBigEndian(metaIt->second, blockBuf);
			out.write(blockBuf, BSIZE);
			++metaIt;
			b++;
		} else if (si < segs.size() && segs[si].start == b) {
			const Segment &sg = segs[si++];
			Node *n = sg.node;
			const uint64_t bytes = std::min<uint64_t>((uint64_t)sg.count * BSIZE, n->size - sg.offset);
			if (!n->sourceFile.empty()) {
				File in(n->sourceFile, "rb");
				in.seek(sg.offset);
				uint64_t left = bytes;
				while (left) {
					const size_t chunk = (size_t)std::min<uint64_t>(left, buf.size());
					in.read(buf.data(), chunk);
					out.write(buf.data(), chunk);
					left -= chunk;
				}
			} else {
				out.write(n->data.data() + sg.offset, (size_t)bytes);
			}
			uint64_t pad = (uint64_t)sg.count * BSIZE - bytes;
			while (pad) {
				const size_t chunk = (size_t)std::min<uint64_t>(pad, zeros.size());
				out.write(zeros.data(), chunk);
				pad -= chunk;
			}
			b += sg.count;
			rep.step((double)b / total, "Disco: " + latin1ToUtf8(n->name));
		} else {
			// free space up to the next used block
			uint64_t nextUsed = total;
			if (metaIt != meta.end())
				nextUsed = std::min<uint64_t>(nextUsed, metaIt->first);
			if (si < segs.size())
				nextUsed = std::min<uint64_t>(nextUsed, segs[si].start);
			while (b < nextUsed) {
				const uint64_t n = std::min<uint64_t>(nextUsed - b, zeros.size() / BSIZE);
				out.write(zeros.data(), (size_t)(n * BSIZE));
				b += n;
			}
		}
	}
}

} // namespace conv
