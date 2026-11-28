/* ScummVM-AGA Converter - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CONV_ICON_H
#define CONV_ICON_H

#include "util.h"

namespace conv {

// .info files, struct DiskObject as icon.library stores it.
// 2 bitplanes, WB 2/3 palette: grey, black, white, blue.
enum class IconKind { Disk, Drawer, Tool, Project };

// defaultTool: what Workbench runs with a project icon as argument
// ("ScummVM:ScummVM-v7"); ScummVM then plays the game in the icon's drawer.
Bytes makeIcon(IconKind kind, const std::string &defaultTool = std::string(),
			   const std::vector<std::string> &toolTypes = std::vector<std::string>());

} // namespace conv

#endif
