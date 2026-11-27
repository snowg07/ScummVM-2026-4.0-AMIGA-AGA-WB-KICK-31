/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_UTIL_H
#define CONV_UTIL_H

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace conv {

typedef std::vector<uint8_t> Bytes;

/** Errors shown to the user (Italian text). */
struct Error : std::runtime_error {
	explicit Error(const std::string &msg) : std::runtime_error(msg) {}
};

/** Progress and log callbacks shared by all the steps. */
struct Reporter {
	std::function<void(const std::string &)> log;
	std::function<void(double fraction, const std::string &what)> progress;
	std::function<bool()> cancelled;

	void info(const std::string &s) const { if (log) log(s); }
	void step(double f, const std::string &what) const { if (progress) progress(f, what); }
	void checkCancel() const;
};

std::string format(const char *fmt, ...)
#ifdef __GNUC__
	__attribute__((format(printf, 1, 2)))
#endif
	;

// Byte order helpers
inline uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint32_t rd32le(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
inline uint64_t rd64le(const uint8_t *p) { return (uint64_t)rd32le(p) | ((uint64_t)rd32le(p + 4) << 32); }
inline uint16_t rd16be(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
inline uint32_t rd32be(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
inline void wr16le(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
inline void wr32le(uint8_t *p, uint32_t v) { wr16le(p, (uint16_t)v); wr16le(p + 2, (uint16_t)(v >> 16)); }
inline void wr16be(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
inline void wr32be(uint8_t *p, uint32_t v) { wr16be(p, (uint16_t)(v >> 16)); wr16be(p + 2, (uint16_t)v); }
void put16le(Bytes &b, uint16_t v);
void put32le(Bytes &b, uint32_t v);
void put16be(Bytes &b, uint16_t v);
void put32be(Bytes &b, uint32_t v);

std::string toLower(std::string s);
std::string toUpper(std::string s);
bool endsWithNoCase(const std::string &s, const std::string &suffix);
bool startsWithNoCase(const std::string &s, const std::string &prefix);
std::string baseName(const std::string &path);		// "a/b/c.txt" -> "c.txt"
std::string dirName(const std::string &path);		// "a/b/c.txt" -> "a/b", "c" -> ""
std::string extension(const std::string &path);		// lower case, without dot
std::string stripExtension(const std::string &name);

/** UTF-8 (or CP437 when !utf8) to ISO-8859-1, the Amiga character set ('_' when impossible). */
std::string toLatin1(const std::string &s, bool utf8);
/** ISO-8859-1 to UTF-8 (for the Windows interface and the log). */
std::string latin1ToUtf8(const std::string &s);

/**
 * A name valid on an Amiga FFS volume: no ':' or '/', no control characters,
 * at most 30 characters (an extension is kept when shortening).
 */
std::string amigaName(const std::string &latin1Name, size_t maxLen = 30);

/** Files: thin wrappers that throw conv::Error with the file name. */
class File {
public:
	File() {}
	File(const std::string &path, const char *mode) { open(path, mode); }
	~File() { close(); }
	File(const File &) = delete;
	File &operator=(const File &) = delete;

	void open(const std::string &path, const char *mode);
	void close();
	bool isOpen() const { return _f != nullptr; }
	void read(void *dst, size_t n);
	size_t readSome(void *dst, size_t n);
	void write(const void *src, size_t n);
	void write(const Bytes &b) { if (!b.empty()) write(b.data(), b.size()); }
	void seek(uint64_t pos);
	uint64_t tell();
	uint64_t size();
	const std::string &path() const { return _path; }

private:
	FILE *_f = nullptr;
	std::string _path;
};

Bytes readWholeFile(const std::string &path);
void writeWholeFile(const std::string &path, const Bytes &data);
bool fileExists(const std::string &path);
bool isDirectory(const std::string &path);
uint64_t fileSize(const std::string &path);
void makeDirs(const std::string &path);
void removeTree(const std::string &path);
void removeFile(const std::string &path);
/** Recursive listing: relative paths with '/' separators, directories end with '/'. */
std::vector<std::string> listTree(const std::string &root);
std::string joinPath(const std::string &a, const std::string &b);

/** CRC-16 (polynomial 0xA001, as used by LHA). */
uint16_t crc16(uint16_t crc, const uint8_t *p, size_t n);

/** Local time split for archive and filesystem dates. */
struct DateTime {
	int year, month, day, hour, minute, second;
	static DateTime now();
	uint32_t msdos() const;			// LHA level 0/1
	uint32_t amigaDays() const;		// days since 1 January 1978
	uint32_t amigaMinutes() const { return (uint32_t)(hour * 60 + minute); }
	uint32_t amigaTicks() const { return (uint32_t)(second * 50); }
};

} // namespace conv

#endif
