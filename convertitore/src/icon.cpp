/* ScummVM-AGA Convertitore - prepares SCUMM games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "icon.h"

#include <algorithm>
#include <cstring>

namespace conv {

namespace {

// Pixel art: ' ' grey (0), '#' black (1), '.' white (2), 'o' blue (3)
const char *const kDrawer[] = {
	"                                        ",
	"   ##########                           ",
	"  #..........#                          ",
	" #............############################ ",
	" #.oooooooooooooooooooooooooooooooooooo.# ",
	" #.oooooooooooooooooooooooooooooooooooo.# ",
	" #.oo##################################.# ",
	" #.oo#................................#.# ",
	" #.oo#.##############################.#.# ",
	" #.oo#................................#.# ",
	" #.oo#.##############################.#.# ",
	" #.oo#................................#.# ",
	" #.oo#.####################..........#.#. ",
	" #.oo#................................#.# ",
	" #.oo##################################.# ",
	" #.oooooooooooooooooooooooooooooooooooo.# ",
	" #......................................# ",
	" ######################################## ",
	nullptr
};

const char *const kProject[] = {
	"                                          ",
	"   ####################################   ",
	"  #....................................#  ",
	"  #.##################################.#  ",
	"  #.#oooooooooooooooooooooooooooooooo#.#  ",
	"  #.#oooooooooo..ooooooooooooooooooo#.#  ",
	"  #.#oooooooooo....ooooooooooooooooo#.#  ",
	"  #.#oooooooooo......ooooooooooooooo#.#  ",
	"  #.#oooooooooo........ooooooooooooo#.#  ",
	"  #.#oooooooooo..........ooooooooooo#.#  ",
	"  #.#oooooooooo........ooooooooooooo#.#  ",
	"  #.#oooooooooo......ooooooooooooooo#.#  ",
	"  #.#oooooooooo....ooooooooooooooooo#.#  ",
	"  #.#oooooooooo..ooooooooooooooooooo#.#  ",
	"  #.#oooooooooooooooooooooooooooooooo#.#  ",
	"  #.##################################.#  ",
	"  #....................................#  ",
	"   ####################################   ",
	"            ##............##              ",
	"         ######################           ",
	nullptr
};

const char *const kTool[] = {
	"                                    ",
	"  ################################  ",
	"  #..............................#  ",
	"  #..#######...#######...#.....#.#  ",
	"  #..#.........#.........##...##.#  ",
	"  #..#######...#.........#.#.#.#.#  ",
	"  #........#...#.........#..#..#.#  ",
	"  #..#######...#######...#.....#.#  ",
	"  #..............................#  ",
	"  #.oooooooooooooooooooooooooooo.#  ",
	"  #.oo..oo..oooo..oo..oo....oo.o.#  ",
	"  #.oooooooooooooooooooooooooooo.#  ",
	"  #..............................#  ",
	"  ################################  ",
	nullptr
};

const char *const kDisk[] = {
	"  ##############################  ",
	"  #....#################.......#  ",
	"  #....#oooooooooooooo#.#......#  ",
	"  #....#oooooooooooooo#.#......#  ",
	"  #....#oooooooooooooo#........#  ",
	"  #....################........#  ",
	"  #............................#  ",
	"  #..########################..#  ",
	"  #..#......................#..#  ",
	"  #..#..SCUMMVM.............#..#  ",
	"  #..#......................#..#  ",
	"  #..########################..#  ",
	"  ##############################  ",
	nullptr
};

struct Art {
	int width = 0, height = 0;
	Bytes planes;	// 2 bitplanes, word aligned rows
};

Art render(const char *const *rows) {
	Art a;
	for (int i = 0; rows[i]; i++) {
		a.height++;
		a.width = std::max<int>(a.width, (int)strlen(rows[i]));
	}
	const int wordsPerRow = (a.width + 15) / 16;
	const int bpr = wordsPerRow * 2;
	a.planes.assign((size_t)(2 * bpr * a.height), 0);
	for (int y = 0; y < a.height; y++) {
		const char *r = rows[y];
		for (int x = 0; r[x]; x++) {
			int c = 0;
			switch (r[x]) {
			case '#': c = 1; break;
			case '.': c = 2; break;
			case 'o': c = 3; break;
			default:
				// letters drawn in black (a minimal "SCUMMVM" label)
				c = (r[x] >= 'A' && r[x] <= 'Z') ? 1 : 0;
			}
			for (int p = 0; p < 2; p++)
				if (c & (1 << p))
					a.planes[(size_t)(p * bpr * a.height + y * bpr + x / 8)] |= (uint8_t)(0x80 >> (x & 7));
		}
	}
	return a;
}

void putString(Bytes &b, const std::string &s) {
	put32be(b, (uint32_t)(s.size() + 1));
	b.insert(b.end(), s.begin(), s.end());
	b.push_back(0);
}

} // namespace

Bytes makeIcon(IconKind kind, const std::string &defaultTool, const std::vector<std::string> &toolTypes) {
	const char *const *rows = kind == IconKind::Drawer ? kDrawer
		: kind == IconKind::Project ? kProject
		: kind == IconKind::Tool ? kTool : kDisk;
	const Art art = render(rows);
	const bool drawer = kind == IconKind::Drawer || kind == IconKind::Disk;
	uint8_t type = 0;
	switch (kind) {
	case IconKind::Disk: type = 1; break;		// WBDISK
	case IconKind::Drawer: type = 2; break;		// WBDRAWER
	case IconKind::Tool: type = 3; break;		// WBTOOL
	case IconKind::Project: type = 4; break;	// WBPROJECT
	}

	Bytes b;
	put16be(b, 0xE310);			// WB_DISKMAGIC
	put16be(b, 1);				// WB_DISKVERSION
	// struct Gadget
	put32be(b, 0);				// NextGadget
	put16be(b, 0);				// LeftEdge
	put16be(b, 0);				// TopEdge
	put16be(b, (uint16_t)art.width);
	put16be(b, (uint16_t)(art.height + 1));
	put16be(b, 0x0004);			// GFLG_GADGIMAGE, complement highlight
	put16be(b, 0x0003);			// GACT_RELVERIFY | GACT_IMMEDIATE
	put16be(b, 0x0001);			// GTYP_BOOLGADGET
	put32be(b, 1);				// GadgetRender: image follows
	put32be(b, 0);				// SelectRender
	put32be(b, 0);				// GadgetText
	put32be(b, 0);				// MutualExclude
	put32be(b, 0);				// SpecialInfo
	put16be(b, 0);				// GadgetID
	put32be(b, 1);				// UserData: WB_DISKREVISION (OS 2+ icon)
	b.push_back(type);
	b.push_back(0);
	put32be(b, defaultTool.empty() ? 0 : 1);
	put32be(b, toolTypes.empty() ? 0 : 1);
	put32be(b, 0x80000000u);	// NO_ICON_POSITION
	put32be(b, 0x80000000u);
	put32be(b, drawer ? 1 : 0);	// DrawerData
	put32be(b, 0);				// ToolWindow
	put32be(b, 0);				// StackSize: default

	if (drawer) {
		// struct NewWindow (48 bytes) + dd_CurrentX/Y
		put16be(b, 60); put16be(b, 40); put16be(b, 420); put16be(b, 160);
		b.push_back(0xFF); b.push_back(0xFF);	// pens
		put32be(b, 0); put32be(b, 0);			// IDCMP, Flags
		put32be(b, 0); put32be(b, 0); put32be(b, 0); put32be(b, 0); put32be(b, 0);
		put16be(b, 90); put16be(b, 40); put16be(b, 0xFFFF); put16be(b, 0xFFFF);
		put16be(b, 1);							// WBENCHSCREEN
		put32be(b, 0); put32be(b, 0);
	}

	// struct Image
	put16be(b, 0); put16be(b, 0);
	put16be(b, (uint16_t)art.width);
	put16be(b, (uint16_t)art.height);
	put16be(b, 2);				// depth
	put32be(b, 1);				// ImageData follows
	b.push_back(3);				// PlanePick
	b.push_back(0);				// PlaneOnOff
	put32be(b, 0);				// NextImage
	b.insert(b.end(), art.planes.begin(), art.planes.end());

	if (!defaultTool.empty())
		putString(b, defaultTool);
	if (!toolTypes.empty()) {
		put32be(b, (uint32_t)((toolTypes.size() + 1) * 4));
		for (const std::string &t : toolTypes)
			putString(b, t);
	}
	if (drawer) {
		put32be(b, 0);		// dd_Flags: default view
		put16be(b, 0);		// dd_ViewModes: default
	}
	return b;
}

} // namespace conv
