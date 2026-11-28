/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "source.h"

#include <algorithm>
#include <cstring>
#include <zlib.h>

namespace conv {

void InStream::readExact(void *dst, size_t n) {
	uint8_t *p = (uint8_t *)dst;
	while (n) {
		const size_t got = read(p, n);
		if (!got)
			throw Error("Truncated data in the input file.");
		p += got;
		n -= got;
	}
}

void InStream::skip(uint64_t n) {
	uint8_t buf[65536];
	while (n) {
		const size_t chunk = (size_t)std::min<uint64_t>(n, sizeof(buf));
		readExact(buf, chunk);
		n -= chunk;
	}
}

Bytes InStream::readAll() {
	Bytes b((size_t)size());
	if (!b.empty())
		readExact(b.data(), b.size());
	return b;
}

FileRandomAccess::FileRandomAccess(const std::string &path) : _file(path, "rb") {
	_size = _file.size();
}

void FileRandomAccess::readAt(uint64_t offset, void *dst, size_t n) {
	if (offset + n > _size)
		throw Error("Read past the end of the file " + _file.path());
	_file.seek(offset);
	_file.read(dst, n);
}

void MemoryRandomAccess::readAt(uint64_t offset, void *dst, size_t n) {
	if (offset + n > _size)
		throw Error("Read past the end of the data.");
	memcpy(dst, _data + offset, n);
}

void RangeStream::skip(uint64_t n) {
	if (n > _end - _pos)
		throw Error("Truncated data in the input file.");
	_pos += n;
}

size_t RangeStream::read(void *dst, size_t n) {
	const size_t chunk = (size_t)std::min<uint64_t>(n, _end - _pos);
	if (chunk) {
		_ra->readAt(_pos, dst, chunk);
		_pos += chunk;
	}
	return chunk;
}

// ---------------------------------------------------------------- ZIP

namespace {

// deflate entry, inflated on the fly, CRC checked at the end
class InflateStream : public InStream {
public:
	InflateStream(RandomAccess *ra, uint64_t start, uint64_t compSize, uint64_t size, uint32_t crc, const std::string &name)
		: _ra(ra), _pos(start), _end(start + compSize), _size(size), _crc(crc), _name(name) {
		memset(&_z, 0, sizeof(_z));
		if (inflateInit2(&_z, -MAX_WBITS) != Z_OK)
			throw Error("zlib: initialization failed.");
	}
	~InflateStream() override { inflateEnd(&_z); }

	size_t read(void *dst, size_t n) override {
		if (_done || !n)
			return 0;
		_z.next_out = (Bytef *)dst;
		_z.avail_out = (uInt)std::min<size_t>(n, 1 << 30);
		while (_z.avail_out) {
			if (!_z.avail_in && _pos < _end) {
				const size_t chunk = (size_t)std::min<uint64_t>(sizeof(_in), _end - _pos);
				_ra->readAt(_pos, _in, chunk);
				_pos += chunk;
				_z.next_in = _in;
				_z.avail_in = (uInt)chunk;
			}
			const int r = inflate(&_z, Z_NO_FLUSH);
			if (r == Z_STREAM_END) {
				_done = true;
				break;
			}
			if (r != Z_OK && !(r == Z_BUF_ERROR && _z.avail_in == 0 && _pos < _end))
				throw Error("Damaged ZIP (" + _name + ").");
			if (r == Z_BUF_ERROR && _pos >= _end && !_z.avail_in)
				throw Error("Truncated ZIP (" + _name + ").");
		}
		const size_t got = n - _z.avail_out;
		_check = crc32(_check, (const Bytef *)dst, (uInt)got);
		_produced += got;
		if (_done && (_produced != _size || _check != _crc))
			throw Error("Damaged ZIP, CRC check failed (" + _name + ").");
		return got;
	}
	uint64_t size() const override { return _size; }

private:
	RandomAccess *_ra;
	uint64_t _pos, _end, _size, _produced = 0;
	uint32_t _crc, _check = 0;
	std::string _name;
	z_stream _z;
	Bytef _in[65536];
	bool _done = false;
};

// stored entry, CRC checked at the end unless skip() was used
class StoredStream : public RangeStream {
public:
	StoredStream(RandomAccess *ra, uint64_t start, uint64_t size, uint32_t crc, const std::string &name)
		: RangeStream(ra, start, size), _left(size), _crc(crc), _name(name) {}
	size_t read(void *dst, size_t n) override {
		const size_t got = RangeStream::read(dst, n);
		_check = crc32(_check, (const Bytef *)dst, (uInt)got);
		_left -= got;
		if (!_left && got && _verify && _check != _crc)
			throw Error("Damaged ZIP, CRC check failed (" + _name + ").");
		return got;
	}
	void skip(uint64_t n) override {
		RangeStream::skip(n);	// no CRC check after this
		_left -= n;
		_verify = false;
	}
private:
	uint64_t _left;
	uint32_t _crc, _check = 0;
	bool _verify = true;
	std::string _name;
};

} // namespace

ZipSource::ZipSource(std::unique_ptr<RandomAccess> ra) : _ra(std::move(ra)) {
	const uint64_t fsize = _ra->size();
	if (fsize < 22)
		throw Error("The file is not a ZIP archive.");

	// EOCD (PK\5\6) is within the last 22 bytes + 64 KB of comment
	const size_t tail = (size_t)std::min<uint64_t>(fsize, 65536 + 22);
	Bytes buf(tail);
	_ra->readAt(fsize - tail, buf.data(), tail);
	int64_t eocd = -1;
	for (int64_t i = (int64_t)tail - 22; i >= 0; i--) {
		if (rd32le(&buf[i]) == 0x06054b50) {
			eocd = i;
			break;
		}
	}
	if (eocd < 0)
		throw Error("The file is not a ZIP archive (no central directory).");
	const uint8_t *e = &buf[eocd];
	uint64_t count = rd16le(e + 10);
	uint64_t cdSize = rd32le(e + 12);
	uint64_t cdOffset = rd32le(e + 16);

	// zip64: the locator (PK\6\7) just before the EOCD points to the zip64 EOCD (PK\6\6)
	const uint64_t eocdPos = fsize - tail + eocd;
	if ((count == 0xFFFF || cdSize == 0xFFFFFFFF || cdOffset == 0xFFFFFFFF) && eocdPos >= 20) {
		uint8_t loc[20];
		_ra->readAt(eocdPos - 20, loc, 20);
		if (rd32le(loc) == 0x07064b50) {
			uint8_t z[56];
			_ra->readAt(rd64le(loc + 8), z, 56);
			if (rd32le(z) != 0x06064b50)
				throw Error("Damaged ZIP64.");
			count = rd64le(z + 32);
			cdSize = rd64le(z + 40);
			cdOffset = rd64le(z + 48);
		}
	}
	if (cdOffset + cdSize > fsize)
		throw Error("Damaged ZIP (central directory outside the file).");

	Bytes cd((size_t)cdSize);
	_ra->readAt(cdOffset, cd.data(), cd.size());
	size_t p = 0;
	for (uint64_t n = 0; n < count; n++) {
		if (p + 46 > cd.size() || rd32le(&cd[p]) != 0x02014b50)
			throw Error("Damaged ZIP (central directory entry).");
		const uint8_t *h = &cd[p];
		Item it;
		it.flags = rd16le(h + 8);
		it.method = rd16le(h + 10);
		it.crc = rd32le(h + 16);
		it.compSize = rd32le(h + 20);
		it.size = rd32le(h + 24);
		const uint16_t nameLen = rd16le(h + 28), extraLen = rd16le(h + 30), commentLen = rd16le(h + 32);
		it.localOffset = rd32le(h + 42);
		if (p + 46 + nameLen + extraLen + commentLen > cd.size())
			throw Error("Damaged ZIP.");
		const std::string rawName((const char *)h + 46, nameLen);
		// zip64 extra field (id 1): only the fields set to 0xFFFFFFFF, in this order
		const uint8_t *x = h + 46 + nameLen, *xend = x + extraLen;
		while (x + 4 <= xend) {
			const uint16_t id = rd16le(x), len = rd16le(x + 2);
			if (id == 0x0001) {
				const uint8_t *f = x + 4;
				if (it.size == 0xFFFFFFFF) { it.size = rd64le(f); f += 8; }
				if (it.compSize == 0xFFFFFFFF) { it.compSize = rd64le(f); f += 8; }
				if (it.localOffset == 0xFFFFFFFF) { it.localOffset = rd64le(f); }
			}
			x += 4 + len;
		}
		p += 46 + nameLen + extraLen + commentLen;

		std::string name = rawName;
		std::replace(name.begin(), name.end(), '\\', '/');
		while (!name.empty() && name[0] == '/')
			name.erase(0, 1);
		if (name.empty() || startsWithNoCase(name, "__MACOSX/"))
			continue;

		SourceEntry se;
		const bool utf8 = (it.flags & 0x800) != 0;
		se.path = toLatin1(name, utf8);
		se.display = utf8 ? name : latin1ToUtf8(se.path);
		se.isDir = name.back() == '/';
		if (se.isDir) {
			se.path.pop_back();
			se.display.pop_back();
		}
		se.size = it.size;
		se.index = _items.size();
		_items.push_back(it);
		_entries.push_back(se);
	}
}

uint64_t ZipSource::dataOffset(const Item &it) {
	uint8_t lh[30];
	_ra->readAt(it.localOffset, lh, 30);
	if (rd32le(lh) != 0x04034b50)
		throw Error("Damaged ZIP (local header).");
	return it.localOffset + 30 + rd16le(lh + 26) + rd16le(lh + 28);
}

std::unique_ptr<InStream> ZipSource::open(const SourceEntry &e) {
	const Item &it = _items[e.index];
	if (it.flags & 1)
		throw Error("Password-protected ZIP: not supported (" + e.display + ").");
	const uint64_t start = dataOffset(it);
	if (it.method == 0)
		return std::unique_ptr<InStream>(new StoredStream(_ra.get(), start, it.size, it.crc, e.display));
	if (it.method == 8)
		return std::unique_ptr<InStream>(new InflateStream(_ra.get(), start, it.compSize, it.size, it.crc, e.display));
	throw Error(format("ZIP compression method %u not supported (%s): compress the file again with normal ZIP compression (Deflate).",
					   it.method, e.display.c_str()));
}

namespace {
class SubRandomAccess : public RandomAccess {
public:
	SubRandomAccess(RandomAccess *ra, uint64_t start, uint64_t size) : _ra(ra), _start(start), _size(size) {}
	uint64_t size() const override { return _size; }
	void readAt(uint64_t offset, void *dst, size_t n) override {
		if (offset + n > _size)
			throw Error("Read past the end of the data.");
		_ra->readAt(_start + offset, dst, n);
	}
private:
	RandomAccess *_ra;
	uint64_t _start, _size;
};
} // namespace

std::unique_ptr<RandomAccess> ZipSource::openRandom(const SourceEntry &e) {
	const Item &it = _items[e.index];
	if (it.method != 0 || (it.flags & 1))
		return nullptr;
	return std::unique_ptr<RandomAccess>(new SubRandomAccess(_ra.get(), dataOffset(it), it.size));
}

// ---------------------------------------------------------------- folder

DirSource::DirSource(const std::string &root) : _root(root) {
	for (const std::string &rel : listTree(root)) {
		SourceEntry se;
		std::string p = rel;
		se.isDir = !p.empty() && p.back() == '/';
		if (se.isDir)
			p.pop_back();
		se.display = p;
		se.path = toLatin1(p, true);
		se.size = se.isDir ? 0 : fileSize(joinPath(root, p));
		se.index = _fsPaths.size();
		_fsPaths.push_back(p);
		_entries.push_back(se);
	}
}

namespace {
class FileStream : public InStream {
public:
	explicit FileStream(const std::string &path) : _f(path, "rb") { _size = _f.size(); }
	size_t read(void *dst, size_t n) override { return _f.readSome(dst, n); }
	uint64_t size() const override { return _size; }
private:
	File _f;
	uint64_t _size;
};
} // namespace

std::unique_ptr<InStream> DirSource::open(const SourceEntry &e) {
	return std::unique_ptr<InStream>(new FileStream(joinPath(_root, _fsPaths[e.index])));
}

std::unique_ptr<RandomAccess> DirSource::openRandom(const SourceEntry &e) {
	return std::unique_ptr<RandomAccess>(new FileRandomAccess(joinPath(_root, _fsPaths[e.index])));
}

std::unique_ptr<Source> openSource(const std::string &path) {
	std::unique_ptr<Source> s;
	std::string label = baseName(path);
	if (!fileExists(path))
		throw Error("Cannot find " + path);
	if (!isDirectory(path)) {
		s.reset(new ZipSource(std::unique_ptr<RandomAccess>(new FileRandomAccess(path))));
		label = stripExtension(label);
	} else {
		s.reset(new DirSource(path));
	}
	s->label = label;
	return s;
}

void copyToFile(InStream &in, const std::string &dest, const std::function<void(uint64_t)> &tick) {
	File out(dest, "wb");
	std::vector<uint8_t> buf(1 << 18);
	for (;;) {
		const size_t got = in.read(buf.data(), buf.size());
		if (!got)
			break;
		out.write(buf.data(), got);
		if (tick)
			tick(got);
	}
}

} // namespace conv
