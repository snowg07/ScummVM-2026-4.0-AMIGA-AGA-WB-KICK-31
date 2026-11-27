/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "util.h"

#include <algorithm>
#include <cstdarg>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace conv {

void Reporter::checkCancel() const {
	if (cancelled && cancelled())
		throw Error("Conversione annullata.");
}

std::string format(const char *fmt, ...) {
	char buf[1024];
	va_list va;
	va_start(va, fmt);
	vsnprintf(buf, sizeof(buf), fmt, va);
	va_end(va);
	return buf;
}

void put16le(Bytes &b, uint16_t v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
void put32le(Bytes &b, uint32_t v) { put16le(b, (uint16_t)v); put16le(b, (uint16_t)(v >> 16)); }
void put16be(Bytes &b, uint16_t v) { b.push_back((uint8_t)(v >> 8)); b.push_back((uint8_t)v); }
void put32be(Bytes &b, uint32_t v) { put16be(b, (uint16_t)(v >> 16)); put16be(b, (uint16_t)v); }

std::string toLower(std::string s) {
	for (char &c : s)
		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
	return s;
}

std::string toUpper(std::string s) {
	for (char &c : s)
		if (c >= 'a' && c <= 'z')
			c = (char)(c - 'a' + 'A');
	return s;
}

bool endsWithNoCase(const std::string &s, const std::string &suffix) {
	return s.size() >= suffix.size() && toLower(s.substr(s.size() - suffix.size())) == toLower(suffix);
}

bool startsWithNoCase(const std::string &s, const std::string &prefix) {
	return s.size() >= prefix.size() && toLower(s.substr(0, prefix.size())) == toLower(prefix);
}

std::string baseName(const std::string &path) {
	std::string p = path;
	while (!p.empty() && p.back() == '/')
		p.pop_back();
	const size_t i = p.find_last_of('/');
	return i == std::string::npos ? p : p.substr(i + 1);
}

std::string dirName(const std::string &path) {
	std::string p = path;
	while (!p.empty() && p.back() == '/')
		p.pop_back();
	const size_t i = p.find_last_of('/');
	return i == std::string::npos ? std::string() : p.substr(0, i);
}

std::string extension(const std::string &path) {
	const std::string b = baseName(path);
	const size_t i = b.find_last_of('.');
	return i == std::string::npos ? std::string() : toLower(b.substr(i + 1));
}

std::string stripExtension(const std::string &name) {
	const size_t i = name.find_last_of('.');
	return (i == std::string::npos || i == 0) ? name : name.substr(0, i);
}

// CP437 upper half to Unicode
static const uint16_t kCp437[128] = {
	0xC7, 0xFC, 0xE9, 0xE2, 0xE4, 0xE0, 0xE5, 0xE7, 0xEA, 0xEB, 0xE8, 0xEF, 0xEE, 0xEC, 0xC4, 0xC5,
	0xC9, 0xE6, 0xC6, 0xF4, 0xF6, 0xF2, 0xFB, 0xF9, 0xFF, 0xD6, 0xDC, 0xA2, 0xA3, 0xA5, 0x20A7, 0x192,
	0xE1, 0xED, 0xF3, 0xFA, 0xF1, 0xD1, 0xAA, 0xBA, 0xBF, 0x2310, 0xAC, 0xBD, 0xBC, 0xA1, 0xAB, 0xBB,
	0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
	0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
	0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
	0x3B1, 0xDF, 0x393, 0x3C0, 0x3A3, 0x3C3, 0xB5, 0x3C4, 0x3A6, 0x398, 0x3A9, 0x3B4, 0x221E, 0x3C6, 0x3B5, 0x2229,
	0x2261, 0xB1, 0x2265, 0x2264, 0x2320, 0x2321, 0xF7, 0x2248, 0xB0, 0x2219, 0xB7, 0x221A, 0x207F, 0xB2, 0x25A0, 0xA0
};

std::string toLatin1(const std::string &s, bool utf8) {
	std::string out;
	for (size_t i = 0; i < s.size();) {
		const uint8_t c = (uint8_t)s[i];
		uint32_t cp;
		if (c < 0x80) {
			cp = c;
			i++;
		} else if (!utf8) {
			cp = kCp437[c - 0x80];
			i++;
		} else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
			cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
			i += 2;
		} else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
			cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
			i += 3;
		} else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
			cp = 0x10000;	// outside Latin-1 anyway
			i += 4;
		} else {
			cp = '_';
			i++;
		}
		out += (cp < 0x100) ? (char)cp : '_';
	}
	return out;
}

std::string latin1ToUtf8(const std::string &s) {
	std::string out;
	for (unsigned char c : s) {
		if (c < 0x80) {
			out += (char)c;
		} else {
			out += (char)(0xC0 | (c >> 6));
			out += (char)(0x80 | (c & 0x3F));
		}
	}
	return out;
}

std::string amigaName(const std::string &latin1Name, size_t maxLen) {
	std::string n;
	for (unsigned char c : latin1Name) {
		if (c < 0x20 || c == ':' || c == '/' || c == '\\' || c == '"' || c == 0x7F || (c >= 0x80 && c < 0xA0))
			n += '_';
		else
			n += (char)c;
	}
	while (!n.empty() && (n.back() == ' ' || n.back() == '.'))
		n.pop_back();
	if (n.empty())
		n = "_";
	if (n.size() > maxLen) {
		const size_t dot = n.find_last_of('.');
		if (dot != std::string::npos && dot > 0 && n.size() - dot <= 6) {
			const std::string ext = n.substr(dot);
			n = n.substr(0, maxLen - ext.size()) + ext;
		} else {
			n = n.substr(0, maxLen);
		}
	}
	return n;
}

#ifdef _WIN32
static std::wstring widen(const std::string &utf8) {
	if (utf8.empty())
		return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), nullptr, 0);
	std::wstring w(n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), &w[0], n);
	return w;
}
#endif

static fs::path fsPath(const std::string &utf8) {
#ifdef _WIN32
	return fs::path(widen(utf8));
#else
	return fs::path(utf8);
#endif
}

static std::string fsString(const fs::path &p) {
#ifdef _WIN32
	const std::wstring w = p.wstring();
	if (w.empty())
		return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
	std::string s(n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
	std::replace(s.begin(), s.end(), '\\', '/');
	return s;
#else
	return p.string();
#endif
}

void File::open(const std::string &path, const char *mode) {
	close();
	_path = path;
#ifdef _WIN32
	_f = _wfopen(widen(path).c_str(), widen(mode).c_str());
#else
	_f = fopen(path.c_str(), mode);
#endif
	if (!_f)
		throw Error("Impossibile aprire il file " + path);
}

void File::close() {
	if (_f)
		fclose(_f);
	_f = nullptr;
}

void File::read(void *dst, size_t n) {
	if (n && fread(dst, 1, n, _f) != n)
		throw Error("Errore di lettura (file troncato?): " + _path);
}

size_t File::readSome(void *dst, size_t n) {
	return fread(dst, 1, n, _f);
}

void File::write(const void *src, size_t n) {
	if (n && fwrite(src, 1, n, _f) != n)
		throw Error("Errore di scrittura (disco pieno?): " + _path);
}

void File::seek(uint64_t pos) {
#ifdef _WIN32
	if (_fseeki64(_f, (long long)pos, SEEK_SET) != 0)
#else
	if (fseeko(_f, (off_t)pos, SEEK_SET) != 0)
#endif
		throw Error("Errore di posizionamento nel file " + _path);
}

uint64_t File::tell() {
#ifdef _WIN32
	return (uint64_t)_ftelli64(_f);
#else
	return (uint64_t)ftello(_f);
#endif
}

uint64_t File::size() {
	const uint64_t pos = tell();
#ifdef _WIN32
	_fseeki64(_f, 0, SEEK_END);
#else
	fseeko(_f, 0, SEEK_END);
#endif
	const uint64_t s = tell();
	seek(pos);
	return s;
}

Bytes readWholeFile(const std::string &path) {
	File f(path, "rb");
	const uint64_t n = f.size();
	Bytes b((size_t)n);
	f.read(b.data(), b.size());
	return b;
}

void writeWholeFile(const std::string &path, const Bytes &data) {
	File f(path, "wb");
	f.write(data);
}

bool fileExists(const std::string &path) {
	std::error_code ec;
	return fs::exists(fsPath(path), ec);
}

bool isDirectory(const std::string &path) {
	std::error_code ec;
	return fs::is_directory(fsPath(path), ec);
}

uint64_t fileSize(const std::string &path) {
	std::error_code ec;
	const uintmax_t s = fs::file_size(fsPath(path), ec);
	return ec ? 0 : (uint64_t)s;
}

void makeDirs(const std::string &path) {
	std::error_code ec;
	fs::create_directories(fsPath(path), ec);
	if (ec && !fs::is_directory(fsPath(path)))
		throw Error("Impossibile creare la cartella " + path);
}

void removeTree(const std::string &path) {
	std::error_code ec;
	fs::remove_all(fsPath(path), ec);
}

void removeFile(const std::string &path) {
	std::error_code ec;
	fs::remove(fsPath(path), ec);
}

std::vector<std::string> listTree(const std::string &root) {
	std::vector<std::string> out;
	const fs::path base = fsPath(root);
	std::error_code ec;
	for (fs::recursive_directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
		std::string rel = fsString(it->path().lexically_relative(base));	// links stay inside the folder
		if (it->is_directory(ec))
			rel += '/';
		out.push_back(rel);
	}
	std::sort(out.begin(), out.end());
	return out;
}

std::string joinPath(const std::string &a, const std::string &b) {
	if (a.empty())
		return b;
	if (a.back() == '/' || a.back() == '\\')
		return a + b;
	return a + "/" + b;
}

uint16_t crc16(uint16_t crc, const uint8_t *p, size_t n) {
	static uint16_t table[256];
	static bool ready = false;
	if (!ready) {
		for (int i = 0; i < 256; i++) {
			uint16_t r = (uint16_t)i;
			for (int k = 0; k < 8; k++)
				r = (r & 1) ? (uint16_t)((r >> 1) ^ 0xA001) : (uint16_t)(r >> 1);
			table[i] = r;
		}
		ready = true;
	}
	while (n--)
		crc = (uint16_t)(table[(crc ^ *p++) & 0xFF] ^ (crc >> 8));
	return crc;
}

DateTime DateTime::now() {
	const time_t t = time(nullptr);
	struct tm lt;
#ifdef _WIN32
	localtime_s(&lt, &t);
#else
	localtime_r(&t, &lt);
#endif
	DateTime d;
	d.year = lt.tm_year + 1900;
	d.month = lt.tm_mon + 1;
	d.day = lt.tm_mday;
	d.hour = lt.tm_hour;
	d.minute = lt.tm_min;
	d.second = lt.tm_sec;
	return d;
}

uint32_t DateTime::msdos() const {
	const uint32_t date = (uint32_t)(((year - 1980) << 9) | (month << 5) | day);
	const uint32_t time = (uint32_t)((hour << 11) | (minute << 5) | (second / 2));
	return (date << 16) | time;
}

uint32_t DateTime::amigaDays() const {
	// days from 1978-01-01
	static const int cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	uint32_t days = 0;
	for (int y = 1978; y < year; y++)
		days += ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 366 : 365;
	days += cum[month - 1] + (day - 1);
	if (month > 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0))
		days++;
	return days;
}

} // namespace conv
