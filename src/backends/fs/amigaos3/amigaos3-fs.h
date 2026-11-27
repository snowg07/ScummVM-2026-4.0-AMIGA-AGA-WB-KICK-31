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

/**
 * Filesystem node for classic AmigaOS 3.x (dos.library v37+).
 *
 * Unlike the MorphOS/OS4 implementations no DOS lock is kept per node:
 * the node only stores its native path and locks it on demand. This keeps
 * directory listings fast on FFS and avoids leaking locks.
 *
 * Path conventions (native AmigaOS):
 *  - ""            : virtual root, lists the mounted volumes
 *  - "DH0:"        : volume root
 *  - "DH0:Games/"  : directory (always ends with '/' or ':')
 *  - "DH0:Games/x" : file
 *
 * No AmigaOS header is included here on purpose: the NDK inline headers
 * define function-like macros (Read, Write, Lock, Wait...) that clash with
 * ScummVM identifiers.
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
	/** Creates the virtual root node (volume list). */
	AmigaOS3FilesystemNode();

	/** Creates a node for the given native path, examining it on disk. */
	explicit AmigaOS3FilesystemNode(const Common::String &path);

	/** Creates a node whose type is already known (no disk access). */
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

	/** Returns the absolute path of the program directory (PROGDIR:), or "" on failure. */
	static Common::String getProgramDirectory();
};

#endif
