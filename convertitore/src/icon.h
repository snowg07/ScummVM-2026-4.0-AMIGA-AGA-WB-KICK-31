/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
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

/**
 * Workbench icons (.info, struct DiskObject as stored by icon.library):
 * 2 bitplanes, Workbench 2/3 palette (grey, black, white, blue).
 */
enum class IconKind { Disk, Drawer, Tool, Project };

/**
 * defaultTool: for projects, the program Workbench starts with the project
 * as argument (e.g. "ScummVM:ScummVM-v7"); ScummVM then plays the game in
 * the drawer of the icon.
 */
Bytes makeIcon(IconKind kind, const std::string &defaultTool = std::string(),
			   const std::vector<std::string> &toolTypes = std::vector<std::string>());

} // namespace conv

#endif
