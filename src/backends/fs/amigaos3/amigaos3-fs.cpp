/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#if defined(__amigaos3__)

#include "backends/fs/amigaos3/amigaos3-fs.h"
#include "backends/fs/stdiostream.h"
#include "common/array.h"
#include "common/debug.h"
#include "common/stream.h"
#include "backends/platform/amigaaga/osystem_amigaaga.h"

// NDK last, see amigaos3-fs.h
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>

namespace {

const int kPathBufferSize = 512;
const int kReadBufferSize = 32 * 1024;
const int kFirstFillSize = 4 * 1024;

/*
 * Game data read stream on plain dos.library. libnix stdio drops its buffer
 * on every fseek() and refills all 32 KB on the next read, so scanning
 * Drascula's 32 MB ARJ PACKET.001 (1145 headers, a seek past each file)
 * read the whole thing, minutes on an A1200.
 * Here seek() only moves _pos. First refill after a seek is 4 KB, doubling
 * up to 32 KB while reads stay sequential. Reads >= 32 KB skip the buffer.
 */
class AmigaOS3ReadStream : public Common::SeekableReadStream {
public:
	static AmigaOS3ReadStream *open(const Common::String &path) {
		BPTR fh = Open((CONST_STRPTR)path.c_str(), MODE_OLDFILE);
		if (!fh)
			return nullptr;
		Seek(fh, 0, OFFSET_END);
		const LONG size = Seek(fh, 0, OFFSET_BEGINNING);
		if (size < 0) {
			Close(fh);
			return nullptr;
		}
		return new AmigaOS3ReadStream(fh, size);
	}

	~AmigaOS3ReadStream() override {
		Close(_fh);
		free(_buffer);
	}

	bool err() const override { return _err; }
	void clearErr() override { _err = false; _eos = false; }
	bool eos() const override { return _eos; }
	int64 pos() const override { return _pos; }
	int64 size() const override { return _size; }

	bool seek(int64 offset, int whence = SEEK_SET) override {
		int64 target = offset;
		if (whence == SEEK_CUR)
			target = _pos + offset;
		else if (whence == SEEK_END)
			target = _size + offset;
		if (target < 0 || target > _size) {
			_err = true;
			return false;
		}
		_pos = target;
		_eos = false;
		return true;
	}

	uint32 read(void *dataPtr, uint32 dataSize) override {
		byte *dst = (byte *)dataPtr;
		uint32 done = 0;
		while (done < dataSize) {
			if (_pos >= _size) {
				_eos = true;
				break;
			}
			if (_pos >= _bufStart && _pos < _bufStart + _bufLen) {
				const uint32 n = MIN<uint32>(dataSize - done, (uint32)(_bufStart + _bufLen - _pos));
				memcpy(dst + done, _buffer + (_pos - _bufStart), n);
				done += n;
				_pos += n;
				continue;
			}
			const uint32 left = dataSize - done;
			if (left >= (uint32)kReadBufferSize || !_buffer) {
				// big read (or no buffer), straight into the caller's memory
				const LONG n = readAt(dst + done, MIN<int64>(left, _size - _pos));
				if (n <= 0)
					break;
				done += n;
				_pos += n;
				continue;
			}
			// small after a seek, grows while sequential
			_fill = (_pos == _bufStart + _bufLen) ? MIN(_fill * 2, kReadBufferSize) : kFirstFillSize;
			const LONG n = readAt(_buffer, MIN<int64>(_fill, _size - _pos));
			if (n <= 0) {
				_bufLen = 0;
				break;
			}
			_bufStart = _pos;
			_bufLen = n;
		}
		return done;
	}

private:
	AmigaOS3ReadStream(BPTR fh, int64 size) : _fh(fh), _size(size) {
		_buffer = (byte *)malloc(kReadBufferSize);
	}

	// Seek() only if the DOS file position isn't at _pos already
	LONG readAt(byte *dst, int64 n) {
		if (_filePos != _pos) {
			if (Seek(_fh, (LONG)_pos, OFFSET_BEGINNING) < 0) {
				_err = true;
				return -1;
			}
			_filePos = _pos;
		}
		const LONG got = Read(_fh, dst, (LONG)n);
		if (got < 0) {
			_err = true;
			return -1;
		}
		_filePos += got;
		if (got == 0)
			_eos = true;
		return got;
	}

	BPTR _fh;
	int64 _size;
	int64 _pos = 0;
	int64 _filePos = 0;
	byte *_buffer = nullptr;
	int64 _bufStart = 0;
	int64 _bufLen = 0;
	int _fill = kFirstFillSize;
	bool _eos = false;
	bool _err = false;
};

bool isSeparator(char c) {
	return c == '/' || c == ':';
}

/*
 * For Lock()/CreateDir(): no trailing '/', volume roots keep the ':'.
 * Always put the result in a named variable. The <proto/dos.h> macros copy
 * their args into locals of a statement expression, so c_str() of a
 * temporary is freed before dos.library gets it. Paths over 23 chars (heap
 * strings) broke like that, Lock() saw an empty name and locked the
 * current dir.
 */
Common::String lockablePath(const Common::String &path) {
	Common::String p(path);
	while (p.size() > 1 && p.lastChar() == '/')
		p.deleteLastChar();
	return p;
}

// "DH0:Games/DOTT/" -> "DOTT", "DH0:" stays "DH0:"
Common::String lastComponent(const Common::String &path) {
	Common::String p = lockablePath(path);
	if (p.empty())
		return p;
	if (p.lastChar() == ':')
		return p;

	int i = (int)p.size() - 1;
	while (i >= 0 && !isSeparator(p[i]))
		i--;
	return Common::String(p.c_str() + i + 1);
}

// dirs get a trailing separator
Common::String pathFromLock(BPTR lock, bool isDirectory) {
	char buffer[kPathBufferSize];
	if (!NameFromLock(lock, (STRPTR)buffer, sizeof(buffer)))
		return Common::String();

	Common::String result(buffer);
	if (isDirectory && !result.empty() && !isSeparator(result.lastChar()))
		result += '/';
	return result;
}

} // End of anonymous namespace

AmigaOS3FilesystemNode::AmigaOS3FilesystemNode()
	: _displayName("Volumes"), _isDirectory(true), _isValid(true) {
}

AmigaOS3FilesystemNode::AmigaOS3FilesystemNode(const Common::String &path, const Common::String &displayName, bool isDirectory)
	: _path(path), _displayName(displayName), _isDirectory(isDirectory), _isValid(true) {
	if (_isDirectory && !_path.empty() && !isSeparator(_path.lastChar()))
		_path += '/';
}

AmigaOS3FilesystemNode::AmigaOS3FilesystemNode(const Common::String &path)
	: _path(path), _isDirectory(false), _isValid(false) {

	if (_path.empty()) {
		_displayName = "Volumes";
		_isDirectory = true;
		_isValid = true;
		return;
	}

	_displayName = lastComponent(_path);

	struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, nullptr);
	if (!fib)
		return;

	const Common::String lockPath = lockablePath(_path);
	BPTR lock = Lock((CONST_STRPTR)lockPath.c_str(), SHARED_LOCK);
	if (lock) {
		if (Examine(lock, fib)) {
			_isValid = true;
			_isDirectory = fib->fib_DirEntryType > 0;
			if (_isDirectory && !isSeparator(_path.lastChar()))
				_path += '/';
		}
		UnLock(lock);
	}

	FreeDosObject(DOS_FIB, fib);
}

bool AmigaOS3FilesystemNode::exists() const {
	if (isRootNode())
		return true;

	const Common::String lockPath = lockablePath(_path);
	BPTR lock = Lock((CONST_STRPTR)lockPath.c_str(), SHARED_LOCK);
	if (!lock)
		return false;
	UnLock(lock);
	return true;
}

AbstractFSNode *AmigaOS3FilesystemNode::getChild(const Common::String &n) const {
	if (!_isDirectory)
		return nullptr;

	if (isRootNode()) {
		// Children of the virtual root are volumes/assigns: "DH0" -> "DH0:"
		Common::String volume(n);
		if (volume.empty() || volume.lastChar() != ':')
			volume += ':';
		return new AmigaOS3FilesystemNode(volume);
	}

	Common::String newPath(_path);
	if (!isSeparator(newPath.lastChar()))
		newPath += '/';
	newPath += n;

	return new AmigaOS3FilesystemNode(newPath);
}

bool AmigaOS3FilesystemNode::getChildren(AbstractFSList &myList, ListMode mode, bool hidden) const {
	if (!_isValid || !_isDirectory)
		return false;

	if (isRootNode()) {
		myList = listVolumes();
		return true;
	}

	struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, nullptr);
	if (!fib)
		return false;

	const Common::String lockPath = lockablePath(_path);
	BPTR lock = Lock((CONST_STRPTR)lockPath.c_str(), SHARED_LOCK);
	if (!lock) {
		FreeDosObject(DOS_FIB, fib);
		return false;
	}

	bool ok = false;
	if (Examine(lock, fib) && fib->fib_DirEntryType > 0) {
		Common::String base(_path);
		if (!isSeparator(base.lastChar()))
			base += '/';

		while (ExNext(lock, fib)) {
			const bool isDir = fib->fib_DirEntryType > 0;
			if ((mode == Common::FSNode::kListDirectoriesOnly && !isDir) ||
				(mode == Common::FSNode::kListFilesOnly && isDir))
				continue;

			const Common::String name((const char *)fib->fib_FileName);
			myList.push_back(new AmigaOS3FilesystemNode(base + name, name, isDir));
		}
		ok = (IoErr() == ERROR_NO_MORE_ENTRIES);
	}

	UnLock(lock);
	FreeDosObject(DOS_FIB, fib);
	return ok;
}

AbstractFSNode *AmigaOS3FilesystemNode::getParent() const {
	if (isRootNode())
		return new AmigaOS3FilesystemNode();

	const Common::String p = lockablePath(_path);

	if (p.contains(':')) {
		// absolute, plain string work, no disk access
		if (p.lastChar() == ':')
			return new AmigaOS3FilesystemNode();	// volume root -> volume list

		int i = (int)p.size() - 1;
		while (i >= 0 && !isSeparator(p[i]))
			i--;
		if (i < 0)
			return new AmigaOS3FilesystemNode();

		const Common::String parentPath(p.c_str(), i + 1);
		return new AmigaOS3FilesystemNode(parentPath, lastComponent(parentPath), true);
	}

	// relative, let dos.library sort it out
	AmigaOS3FilesystemNode *node = nullptr;
	BPTR lock = Lock((CONST_STRPTR)p.c_str(), SHARED_LOCK);
	if (lock) {
		BPTR parent = ParentDir(lock);
		if (parent) {
			const Common::String parentPath = pathFromLock(parent, true);
			if (!parentPath.empty())
				node = new AmigaOS3FilesystemNode(parentPath, lastComponent(parentPath), true);
			UnLock(parent);
		}
		UnLock(lock);
	}

	return node ? node : new AmigaOS3FilesystemNode();
}

AbstractFSList AmigaOS3FilesystemNode::listVolumes() {
	AbstractFSList myList;
	Common::Array<Common::String> names;

	// only copy names while the DOS list is locked, Lock() them after.
	// Lock() inside LockDosList() can deadlock on OS3.
	const ULONG flags = LDF_VOLUMES | LDF_READ;
	struct DosList *dosList = LockDosList(flags);
	if (!dosList)
		return myList;

	while ((dosList = NextDosEntry(dosList, LDF_VOLUMES)) != nullptr) {
		if (dosList->dol_Type != DLT_VOLUME || !dosList->dol_Name || !dosList->dol_Task)
			continue;

		const UBYTE *bstr = (const UBYTE *)BADDR(dosList->dol_Name);
		names.push_back(Common::String((const char *)bstr + 1, bstr[0]));
	}

	UnLockDosList(flags);

	for (uint i = 0; i < names.size(); ++i) {
		const Common::String volume = names[i] + ":";
		BPTR lock = Lock((CONST_STRPTR)volume.c_str(), SHARED_LOCK);
		if (lock) {
			UnLock(lock);
			myList.push_back(new AmigaOS3FilesystemNode(volume, volume, true));
		}
	}

	return myList;
}

Common::SeekableReadStream *AmigaOS3FilesystemNode::createReadStream() {
	const Common::String path = lockablePath(_path);
	Common::SeekableReadStream *readStream = AmigaOS3ReadStream::open(path);
	amigaAGATrace("open %s: %s", _path.c_str(), readStream ? "ok" : "FAILED");
	return readStream;
}

Common::SeekableWriteStream *AmigaOS3FilesystemNode::createWriteStream(bool atomic) {
	return StdioStream::makeFromPath(lockablePath(_path), atomic ?
		StdioStream::WriteMode_WriteAtomic : StdioStream::WriteMode_Write);
}

bool AmigaOS3FilesystemNode::createDirectory() {
	if (isRootNode())
		return false;

	const Common::String dirPath = lockablePath(_path);
	BPTR lock = CreateDir((CONST_STRPTR)dirPath.c_str());
	if (lock) {
		UnLock(lock);
		_isValid = true;
		_isDirectory = true;
		if (!isSeparator(_path.lastChar()))
			_path += '/';
	} else {
		debug(6, "AmigaOS3FilesystemNode::createDirectory(): cannot create '%s'", _path.c_str());
	}

	return _isValid && _isDirectory;
}

Common::String AmigaOS3FilesystemNode::getProgramDirectory() {
	BPTR progDir = GetProgramDir();
	if (progDir) {
		Common::String path = pathFromLock(progDir, true);
		if (!path.empty())
			return path;
	}

	// no PROGDIR:, use the current dir
	BPTR current = Lock((CONST_STRPTR)"", SHARED_LOCK);
	if (current) {
		Common::String path = pathFromLock(current, true);
		UnLock(current);
		return path;
	}

	return Common::String();
}

#endif // defined(__amigaos3__)
