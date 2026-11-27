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

#include "backends/fs/amigaos3/amigaos3-fs-factory.h"
#include "backends/fs/amigaos3/amigaos3-fs.h"

AbstractFSNode *AmigaOS3FilesystemFactory::makeRootFileNode() const {
	return new AmigaOS3FilesystemNode();
}

AbstractFSNode *AmigaOS3FilesystemFactory::makeCurrentDirectoryFileNode() const {
	return new AmigaOS3FilesystemNode(AmigaOS3FilesystemNode::getProgramDirectory());
}

AbstractFSNode *AmigaOS3FilesystemFactory::makeFileNodePath(const Common::String &path) const {
	return new AmigaOS3FilesystemNode(path);
}

#endif
