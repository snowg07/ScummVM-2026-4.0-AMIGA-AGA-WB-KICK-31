/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * The lh5 encoder follows the structure of ar002 by Haruhiko Okumura
 * (public domain), the program the -lh5- format comes from.
 */

#include "lha.h"

#include <algorithm>
#include <cstring>
#include <memory>

namespace conv {

namespace {

const int DICBIT = 13;
const int DICSIZ = 1 << DICBIT;			// 8 KB window
const int MAXMATCH = 256;
const int THRESHOLD = 3;
const int NC = 255 + MAXMATCH + 2 - THRESHOLD;	// 510 literal/length codes
const int CBIT = 9;
const int NP = DICBIT + 1;				// 14 position codes
const int NT = 16 + 3;					// 19 code length codes
const int TBIT = 5;
const int PBIT = 4;
const int NPT = NT > NP ? NT : NP;
const int BLOCK_CODES = 0x4000;			// codes per block (< 65536)
const int HASH_BITS = 15;
const int MAX_CHAIN = 96;

class BitWriter {
public:
	explicit BitWriter(const std::function<void(const uint8_t *, size_t)> &sink) : _sink(sink) {}
	void put(int n, unsigned x) {
		// n <= 16
		_buf = (_buf << n) | (x & ((1u << n) - 1));
		_bits += n;
		while (_bits >= 8) {
			_bits -= 8;
			_out.push_back((uint8_t)(_buf >> _bits));
			if (_out.size() >= 65536)
				flushBytes();
		}
	}
	void finish() {
		if (_bits)
			_out.push_back((uint8_t)(_buf << (8 - _bits)));
		_bits = 0;
		flushBytes();
	}
private:
	void flushBytes() {
		if (!_out.empty())
			_sink(_out.data(), _out.size());
		_out.clear();
	}
	std::function<void(const uint8_t *, size_t)> _sink;
	uint32_t _buf = 0;
	int _bits = 0;
	Bytes _out;
};

/** Huffman tree builder of ar002 (maketree.c): lengths limited to 16 bits, canonical codes. */
class TreeMaker {
public:
	// freq must have room for 2 * n - 1 entries
	int make(int nparm, uint16_t *freqparm, uint8_t *lenparm, uint16_t *codeparm) {
		_n = nparm;
		_freq = freqparm;
		_len = lenparm;
		int avail = _n;
		_heapsize = 0;
		_heap[1] = 0;
		for (int i = 0; i < _n; i++) {
			_len[i] = 0;
			if (_freq[i])
				_heap[++_heapsize] = (int16_t)i;
		}
		if (_heapsize < 2) {
			codeparm[_heap[1]] = 0;
			return _heap[1];
		}
		for (int i = _heapsize / 2; i >= 1; i--)
			downheap(i);
		_sortptr = codeparm;
		int k;
		do {
			const int i = _heap[1];
			if (i < _n)
				*_sortptr++ = (uint16_t)i;
			_heap[1] = _heap[_heapsize--];
			downheap(1);
			const int j = _heap[1];
			if (j < _n)
				*_sortptr++ = (uint16_t)j;
			k = avail++;
			_freq[k] = (uint16_t)(_freq[i] + _freq[j]);
			_heap[1] = (int16_t)k;
			downheap(1);
			_left[k] = (uint16_t)i;
			_right[k] = (uint16_t)j;
		} while (_heapsize > 1);
		_sortptr = codeparm;
		makeLen(k);
		makeCode(nparm, lenparm, codeparm);
		return k;
	}

private:
	void downheap(int i) {
		const int k = _heap[i];
		int j;
		while ((j = 2 * i) <= _heapsize) {
			if (j < _heapsize && _freq[_heap[j]] > _freq[_heap[j + 1]])
				j++;
			if (_freq[k] <= _freq[_heap[j]])
				break;
			_heap[i] = _heap[j];
			i = j;
		}
		_heap[i] = (int16_t)k;
	}
	void countLen(int i, int depth) {
		if (i < _n) {
			_lenCnt[depth < 16 ? depth : 16]++;
		} else {
			countLen(_left[i], depth + 1);
			countLen(_right[i], depth + 1);
		}
	}
	void makeLen(int root) {
		for (int i = 0; i <= 16; i++)
			_lenCnt[i] = 0;
		countLen(root, 0);
		unsigned cum = 0;
		for (int i = 16; i > 0; i--)
			cum += _lenCnt[i] << (16 - i);
		while (cum != (1u << 16)) {
			_lenCnt[16]--;
			for (int i = 15; i > 0; i--) {
				if (_lenCnt[i] != 0) {
					_lenCnt[i]--;
					_lenCnt[i + 1] += 2;
					break;
				}
			}
			cum--;
		}
		for (int i = 16; i > 0; i--) {
			int k = _lenCnt[i];
			while (--k >= 0)
				_len[*_sortptr++] = (uint8_t)i;
		}
	}
	void makeCode(int n, const uint8_t *len, uint16_t *code) {
		uint16_t start[18];
		start[1] = 0;
		for (int i = 1; i <= 16; i++)
			start[i + 1] = (uint16_t)((start[i] + _lenCnt[i]) << 1);
		for (int i = 0; i < n; i++)
			code[i] = start[len[i]]++;
	}

	int _n = 0, _heapsize = 0;
	int16_t _heap[NC + 1];
	uint16_t *_freq = nullptr, *_sortptr = nullptr;
	uint16_t _lenCnt[17];
	uint8_t *_len = nullptr;
	uint16_t _left[2 * NC - 1], _right[2 * NC - 1];
};

class Lh5Encoder {
public:
	explicit Lh5Encoder(const std::function<void(const uint8_t *, size_t)> &sink) : _bits(sink) {
		memset(_cFreq, 0, sizeof(_cFreq));
		memset(_pFreq, 0, sizeof(_pFreq));
	}

	/** 'read' fills a buffer and returns 0 at the end. */
	void run(const std::function<size_t(uint8_t *, size_t)> &read) {
		const size_t BUF = 1 << 20;
		std::vector<uint8_t> buf(BUF + DICSIZ + MAXMATCH);
		std::vector<uint32_t> head(1u << HASH_BITS, 0xFFFFFFFFu);
		std::vector<uint32_t> prev(DICSIZ, 0xFFFFFFFFu);
		uint64_t bufStart = 0;		// absolute position of buf[0]
		size_t bufLen = 0;
		bool eof = false;
		uint64_t cur = 0;

		auto fill = [&]() {
			// keep the window behind 'cur', then append new data
			if (cur - bufStart > (uint64_t)DICSIZ) {
				const size_t drop = (size_t)(cur - bufStart - DICSIZ);
				memmove(buf.data(), buf.data() + drop, bufLen - drop);
				bufLen -= drop;
				bufStart += drop;
			}
			while (!eof && bufLen < buf.size()) {
				const size_t got = read(buf.data() + bufLen, buf.size() - bufLen);
				if (!got)
					eof = true;
				bufLen += got;
			}
		};
		auto at = [&](uint64_t abs) -> uint8_t { return buf[(size_t)(abs - bufStart)]; };
		auto hashAt = [&](uint64_t abs) -> uint32_t {
			const size_t i = (size_t)(abs - bufStart);
			return (((uint32_t)buf[i] << 10) ^ ((uint32_t)buf[i + 1] << 5) ^ buf[i + 2]) & ((1u << HASH_BITS) - 1);
		};
		auto insert = [&](uint64_t abs, uint64_t end) {
			if (abs + 2 < end) {
				const uint32_t h = hashAt(abs);
				prev[(size_t)(abs & (DICSIZ - 1))] = head[h];
				head[h] = (uint32_t)abs;
			}
		};

		fill();
		for (;;) {
			if (!eof && cur + MAXMATCH > bufStart + bufLen)
				fill();
			const uint64_t end = bufStart + bufLen;
			if (cur >= end)
				break;

			// Longest match within the window (greedy, bounded chain)
			int bestLen = 0;
			uint64_t bestPos = 0;
			const int maxLen = (int)std::min<uint64_t>(MAXMATCH, end - cur);
			if (maxLen >= THRESHOLD) {
				uint32_t cand = head[hashAt(cur)];
				int chain = MAX_CHAIN;
				const uint8_t *p = &buf[(size_t)(cur - bufStart)];
				while (cand != 0xFFFFFFFFu && chain-- > 0) {
					const uint64_t c = cand;
					if (c >= cur || cur - c > (uint64_t)DICSIZ || c < bufStart)
						break;
					const uint8_t *q = &buf[(size_t)(c - bufStart)];
					if (q[bestLen] == p[bestLen] && q[0] == p[0]) {
						int l = 0;
						while (l < maxLen && q[l] == p[l])
							l++;
						if (l > bestLen) {
							bestLen = l;
							bestPos = c;
							if (l == maxLen)
								break;
						}
					}
					const uint32_t nxt = prev[(size_t)(c & (DICSIZ - 1))];
					if (nxt == 0xFFFFFFFFu || nxt >= cand)
						break;
					cand = nxt;
				}
			}

			if (bestLen >= THRESHOLD) {
				output(bestLen - THRESHOLD + 256, (unsigned)(cur - bestPos - 1));
				for (int i = 0; i < bestLen; i++)
					insert(cur + i, end);
				cur += bestLen;
			} else {
				output(at(cur), 0);
				insert(cur, end);
				cur++;
			}
		}
		if (_count)
			sendBlock();
		_bits.finish();
	}

private:
	void output(unsigned c, unsigned p) {
		_codes[_count] = (uint16_t)c;
		_pos[_count] = (uint16_t)p;
		_count++;
		_cFreq[c]++;
		if (c >= 256) {
			unsigned q = p, bits = 0;
			while (q) {
				q >>= 1;
				bits++;
			}
			_pFreq[bits]++;
		}
		if (_count == BLOCK_CODES)
			sendBlock();
	}

	void countTFreq() {
		for (int i = 0; i < NT; i++)
			_tFreq[i] = 0;
		int n = NC;
		while (n > 0 && _cLen[n - 1] == 0)
			n--;
		int i = 0;
		while (i < n) {
			const int k = _cLen[i++];
			if (k == 0) {
				int count = 1;
				while (i < n && _cLen[i] == 0) {
					i++;
					count++;
				}
				if (count <= 2)
					_tFreq[0] = (uint16_t)(_tFreq[0] + count);
				else if (count <= 18)
					_tFreq[1]++;
				else if (count == 19) {
					_tFreq[0]++;
					_tFreq[1]++;
				} else
					_tFreq[2]++;
			} else {
				_tFreq[k + 2]++;
			}
		}
	}

	void writePtLen(int n, int nbit, int special) {
		while (n > 0 && _ptLen[n - 1] == 0)
			n--;
		_bits.put(nbit, (unsigned)n);
		int i = 0;
		while (i < n) {
			const int k = _ptLen[i++];
			if (k <= 6)
				_bits.put(3, (unsigned)k);
			else
				_bits.put(k - 3, (1u << (k - 3)) - 2);
			if (i == special) {
				while (i < 6 && _ptLen[i] == 0)
					i++;
				_bits.put(2, (unsigned)((i - 3) & 3));
			}
		}
	}

	void writeCLen() {
		int n = NC;
		while (n > 0 && _cLen[n - 1] == 0)
			n--;
		_bits.put(CBIT, (unsigned)n);
		int i = 0;
		while (i < n) {
			int k = _cLen[i++];
			if (k == 0) {
				int count = 1;
				while (i < n && _cLen[i] == 0) {
					i++;
					count++;
				}
				if (count <= 2) {
					for (k = 0; k < count; k++)
						_bits.put(_ptLen[0], _ptCode[0]);
				} else if (count <= 18) {
					_bits.put(_ptLen[1], _ptCode[1]);
					_bits.put(4, (unsigned)(count - 3));
				} else if (count == 19) {
					_bits.put(_ptLen[0], _ptCode[0]);
					_bits.put(_ptLen[1], _ptCode[1]);
					_bits.put(4, 15);
				} else {
					_bits.put(_ptLen[2], _ptCode[2]);
					_bits.put(CBIT, (unsigned)(count - 20));
				}
			} else {
				_bits.put(_ptLen[k + 2], _ptCode[k + 2]);
			}
		}
	}

	void encodeP(unsigned p) {
		unsigned c = 0, q = p;
		while (q) {
			q >>= 1;
			c++;
		}
		_bits.put(_ptLen[c], _ptCode[c]);
		if (c > 1)
			_bits.put((int)c - 1, p & (0xFFFFu >> (17 - c)));
	}

	void sendBlock() {
		int root = _tree.make(NC, _cFreq, _cLen, _cCode);
		_bits.put(16, (unsigned)_count);
		if (root >= NC) {
			countTFreq();
			root = _tree.make(NT, _tFreq, _ptLen, _ptCode);
			if (root >= NT) {
				writePtLen(NT, TBIT, 3);
			} else {
				_bits.put(TBIT, 0);
				_bits.put(TBIT, (unsigned)root);
			}
			writeCLen();
		} else {
			_bits.put(TBIT, 0);
			_bits.put(TBIT, 0);
			_bits.put(CBIT, 0);
			_bits.put(CBIT, (unsigned)root);
		}
		root = _tree.make(NP, _pFreq, _ptLen, _ptCode);
		if (root >= NP) {
			writePtLen(NP, PBIT, -1);
		} else {
			_bits.put(PBIT, 0);
			_bits.put(PBIT, (unsigned)root);
		}
		for (int i = 0; i < _count; i++) {
			const unsigned c = _codes[i];
			_bits.put(_cLen[c], _cCode[c]);
			if (c >= 256)
				encodeP(_pos[i]);
		}
		_count = 0;
		memset(_cFreq, 0, sizeof(_cFreq));
		memset(_pFreq, 0, sizeof(_pFreq));
	}

	BitWriter _bits;
	TreeMaker _tree;
	uint16_t _codes[BLOCK_CODES], _pos[BLOCK_CODES];
	int _count = 0;
	uint16_t _cFreq[2 * NC - 1], _pFreq[2 * NP - 1], _tFreq[2 * NT - 1];
	uint8_t _cLen[NC], _ptLen[NPT];
	uint16_t _cCode[NC], _ptCode[NPT];
};

} // namespace

Bytes lh5Compress(const uint8_t *data, size_t size) {
	Bytes out;
	size_t pos = 0;
	std::unique_ptr<Lh5Encoder> enc(new Lh5Encoder([&](const uint8_t *p, size_t n) { out.insert(out.end(), p, p + n); }));
	enc->run([&](uint8_t *dst, size_t n) {
		const size_t c = std::min(n, size - pos);
		memcpy(dst, data + pos, c);
		pos += c;
		return c;
	});
	return out;
}

LhaWriter::LhaWriter(const std::string &path) : _out(path, "wb"), _path(path), _time(DateTime::now()) {}

LhaWriter::~LhaWriter() {
	try {
		close();
	} catch (...) {
	}
	removeFile(_path + ".tmp");	// left by an interrupted addFile()
}

void LhaWriter::close() {
	if (_closed)
		return;
	const uint8_t end = 0;	// end of archive
	_out.write(&end, 1);
	_out.close();
	_closed = true;
}

void LhaWriter::writeEntry(const std::string &path, const char *method, uint64_t packed, uint64_t original, uint16_t crc, bool isDir) {
	if (packed > 0xFFFFFFF0ull || original > 0xFFFFFFFFull)
		throw Error("File troppo grande per un archivio LHA: " + path);
	const std::string name = isDir ? std::string() : baseName(path);
	const std::string dir = isDir ? path : dirName(path);
	if (name.size() > 230)
		throw Error("Nome troppo lungo per LHA: " + path);

	// Extended header 0x02: directory, '/' -> 0xFF
	Bytes ext;
	if (!dir.empty()) {
		std::string d = dir + "/";
		for (char &c : d)
			if (c == '/')
				c = (char)0xFF;
		// [type][data][size of the next extended header]; its own size
		// (1 + data + 2) is stored in the base header
		ext.push_back(0x02);
		ext.insert(ext.end(), d.begin(), d.end());
		put16le(ext, 0);	// no further extended header
	}
	const uint16_t extSize = ext.empty() ? 0 : (uint16_t)ext.size();

	Bytes h;
	h.push_back(0);		// header size, below
	h.push_back(0);		// checksum, below
	h.insert(h.end(), method, method + 5);
	put32le(h, (uint32_t)(packed + extSize));	// level 1: includes the extended headers
	put32le(h, (uint32_t)original);
	put32le(h, _time.msdos());
	h.push_back(0x00);	// Amiga protection: ----rwed
	h.push_back(1);		// level 1
	h.push_back((uint8_t)name.size());
	h.insert(h.end(), name.begin(), name.end());
	put16le(h, crc);
	h.push_back('A');	// Amiga
	put16le(h, extSize);
	h[0] = (uint8_t)(h.size() - 2);
	uint8_t sum = 0;
	for (size_t i = 2; i < h.size(); i++)
		sum = (uint8_t)(sum + h[i]);
	h[1] = sum;
	_out.write(h);
	_out.write(ext);
}

void LhaWriter::addDirectory(const std::string &path) {
	writeEntry(path, "-lhd-", 0, 0, 0, true);
}

void LhaWriter::addData(const std::string &path, const Bytes &data) {
	const uint16_t crc = crc16(0, data.data(), data.size());
	Bytes packed = lh5Compress(data.data(), data.size());
	if (packed.size() < data.size()) {
		writeEntry(path, "-lh5-", packed.size(), data.size(), crc, false);
		_out.write(packed);
	} else {
		writeEntry(path, "-lh0-", data.size(), data.size(), crc, false);
		_out.write(data);
	}
}

void LhaWriter::addFile(const std::string &path, const std::string &sourceFile, const Reporter &rep) {
	File in(sourceFile, "rb");
	const uint64_t size = in.size();
	const std::string tmp = _path + ".tmp";
	uint16_t crc = 0;
	uint64_t packed = 0, done = 0;
	{
		File t(tmp, "wb");
		Lh5Encoder enc([&](const uint8_t *p, size_t n) {
			t.write(p, n);
			packed += n;
		});
		enc.run([&](uint8_t *dst, size_t n) {
			rep.checkCancel();
			const size_t got = in.readSome(dst, n);
			crc = crc16(crc, dst, got);
			done += got;
			return got;
		});
	}
	if (done != size)
		throw Error("Errore di lettura: " + sourceFile);

	std::vector<uint8_t> buf(1 << 18);
	if (packed < size) {
		writeEntry(path, "-lh5-", packed, size, crc, false);
		File t(tmp, "rb");
		size_t n;
		while ((n = t.readSome(buf.data(), buf.size())) > 0)
			_out.write(buf.data(), n);
	} else {
		writeEntry(path, "-lh0-", size, size, crc, false);
		in.seek(0);
		size_t n;
		while ((n = in.readSome(buf.data(), buf.size())) > 0)
			_out.write(buf.data(), n);
	}
	removeFile(tmp);
}

} // namespace conv
