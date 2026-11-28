/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_SOURCE_H
#define CONV_SOURCE_H

#include "util.h"

#include <memory>

namespace conv {

// sequential, read() returns 0 only at EOF
class InStream {
public:
	virtual ~InStream() {}
	virtual size_t read(void *dst, size_t n) = 0;
	virtual uint64_t size() const = 0;
	void readExact(void *dst, size_t n);
	virtual void skip(uint64_t n);
	Bytes readAll();
};

class RandomAccess {
public:
	virtual ~RandomAccess() {}
	virtual uint64_t size() const = 0;
	virtual void readAt(uint64_t offset, void *dst, size_t n) = 0;
};

class FileRandomAccess : public RandomAccess {
public:
	explicit FileRandomAccess(const std::string &path);
	uint64_t size() const override { return _size; }
	void readAt(uint64_t offset, void *dst, size_t n) override;
private:
	File _file;
	uint64_t _size;
};

class MemoryRandomAccess : public RandomAccess {
public:
	MemoryRandomAccess(const uint8_t *data, size_t size) : _data(data), _size(size) {}
	uint64_t size() const override { return _size; }
	void readAt(uint64_t offset, void *dst, size_t n) override;
private:
	const uint8_t *_data;
	size_t _size;
};

// byte range of a RandomAccess as a stream (stored ZIP entries)
class RangeStream : public InStream {
public:
	RangeStream(RandomAccess *ra, uint64_t start, uint64_t length) : _ra(ra), _pos(start), _end(start + length), _length(length) {}
	size_t read(void *dst, size_t n) override;
	void skip(uint64_t n) override;
	uint64_t size() const override { return _length; }
private:
	RandomAccess *_ra;
	uint64_t _pos, _end, _length;
};

// one file or directory of the input
struct SourceEntry {
	std::string path;		// Latin-1, '/' separated, relative to the input root
	std::string display;	// UTF-8, for messages
	uint64_t size = 0;
	bool isDir = false;
	size_t index = 0;		// Source's own index (ZIP item / disk path)
};

class Source {
public:
	virtual ~Source() {}
	const std::vector<SourceEntry> &entries() const { return _entries; }
	virtual std::unique_ptr<InStream> open(const SourceEntry &e) = 0;
	// null for compressed (or encrypted) ZIP entries
	virtual std::unique_ptr<RandomAccess> openRandom(const SourceEntry &e) = 0;
	// input name without extension, the default game name
	std::string label;
protected:
	std::vector<SourceEntry> _entries;
};

// stored and deflate entries (zlib), zip64 too
class ZipSource : public Source {
public:
	explicit ZipSource(std::unique_ptr<RandomAccess> ra);
	std::unique_ptr<InStream> open(const SourceEntry &e) override;
	std::unique_ptr<RandomAccess> openRandom(const SourceEntry &e) override;
private:
	struct Item {
		uint64_t localOffset, compSize, size;
		uint16_t method, flags;
		uint32_t crc;
	};
	uint64_t dataOffset(const Item &it);
	std::unique_ptr<RandomAccess> _ra;
	std::vector<Item> _items;
};

class DirSource : public Source {
public:
	explicit DirSource(const std::string &root);
	std::unique_ptr<InStream> open(const SourceEntry &e) override;
	std::unique_ptr<RandomAccess> openRandom(const SourceEntry &e) override;
private:
	std::string _root;
	std::vector<std::string> _fsPaths;	// UTF-8 relative paths as on disk
};

// ZIP file or folder
std::unique_ptr<Source> openSource(const std::string &path);

// 'tick' gets the size of every chunk written
void copyToFile(InStream &in, const std::string &dest, const std::function<void(uint64_t)> &tick = nullptr);

} // namespace conv

#endif
