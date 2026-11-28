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

#ifndef BACKENDS_FS_AMIGAOS3_H
#define BACKENDS_FS_AMIGAOS3_H

#include "backends/fs/abstract-fs.h"

/*
 * AmigaOS 3.x node, dos.library v37+. Keeps just the native path and locks
 * on demand (MorphOS/OS4 hold a lock per node). Faster listings on FFS, no
 * leaked locks.
 *
 *   ""             virtual root, volume list
 *   "DH0:"         volume root
 *   "DH0:Games/"   dir, always ends in '/' or ':'
 *   "DH0:Games/x"  file
 *
 * No Amiga headers in here, the NDK inline macros (Read, Write, Lock,
 * Wait...) clash with ScummVM names.
 */
class AmigaOS3FilesystemNode final : public AbstractFSNode {
protected:
	Common::String _path;
	Common::String _displayName;
	bool _isDirectory;
	bool _isValid;

	bool isRootNode() const { return _path.empty(); }
	static AbstractFSList listVolumes();

public:
	// virtual root (volume list)
	AmigaOS3FilesystemNode();

	// Lock() + Examine() on the path
	explicit AmigaOS3FilesystemNode(const Common::String &path);

	// type already known, no disk access
	AmigaOS3FilesystemNode(const Common::String &path, const Common::String &displayName, bool isDirectory);

	bool exists() const override;
	Common::U32String getDisplayName() const override { return _displayName; }
	Common::String getName() const override { return _displayName; }
	Common::String getPath() const override { return _path; }
	bool isDirectory() const override { return _isDirectory; }
	bool isReadable() const override { return true; }
	bool isWritable() const override { return true; }

	AbstractFSNode *getChild(const Common::String &n) const override;
	bool getChildren(AbstractFSList &list, ListMode mode, bool hidden) const override;
	AbstractFSNode *getParent() const override;

	Common::SeekableReadStream *createReadStream() override;
	Common::SeekableWriteStream *createWriteStream(bool atomic) override;
	bool createDirectory() override;

	// PROGDIR: as an absolute path, "" on failure
	static Common::String getProgramDirectory();
};

#endif
