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


#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "backends/graphics/amigaaga/amigaaga-graphics.h"
#include "backends/graphics/amigaaga/amigaaga-c2p.h"
#include "backends/graphics/amigaaga/amigaaga-copy.h"
#include "backends/platform/amigaaga/osystem_amigaaga.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/textconsole.h"
#include "common/util.h"

// Amiga headers last (NDK inline macros)
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/displayinfo.h>
#include <graphics/modeid.h>
#include <graphics/view.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>

static uint32 s_copyCalls = 0, s_copyBytes = 0, s_copyRows = 0;

namespace {

const Graphics::PixelFormat kOverlayFormat(1, 3, 3, 2, 0, 5, 2, 0, 0);	// RGB332

inline byte rgbToRGB332(byte r, byte g, byte b) {
	return (r & 0xE0) | ((g & 0xE0) >> 3) | (b >> 6);
}

inline int alignDown32(int v) { return v & ~31; }
inline int alignUp32(int v) { return (v + 31) & ~31; }

} // End of anonymous namespace

AmigaAGAGraphicsManager::AmigaAGAGraphicsManager() {
	memset(_planes, 0, sizeof(_planes));
	memset(_dirtyTiles, 0, sizeof(_dirtyTiles));
	memset(_gamePalette, 0, sizeof(_gamePalette));
	memset(_gameToOverlay, 0, sizeof(_gameToOverlay));
	memset(_cursorPalette, 0, sizeof(_cursorPalette));
	for (int i = 0; i < 256; ++i)
		_cursorColorMap[i] = i;

	// fixed RGB332 overlay palette
	for (int i = 0; i < 256; ++i) {
		_overlayPalette[i * 3 + 0] = ((i >> 5) & 7) * 255 / 7;
		_overlayPalette[i * 3 + 1] = ((i >> 2) & 7) * 255 / 7;
		_overlayPalette[i * 3 + 2] = (i & 3) * 255 / 3;
	}

	if (!openDisplay())
		error("Cannot open a 320x256 screen with 256 colours: an AGA chipset (A1200, A4000, CD32) and about 200 KB of free chip RAM are needed");

	_chunkyScreen.create(_screenWidth, _screenHeight, Graphics::PixelFormat::createFormatCLUT8());
	_overlay.create(_screenWidth, _screenHeight, kOverlayFormat);
	_gameScreen.create(320, 200, Graphics::PixelFormat::createFormatCLUT8());
	// Surface::create() only asserts, and release builds have no asserts:
	// with a null buffer the drawing would go to address 0
	if (!_chunkyScreen.getPixels() || !_overlay.getPixels() || !_gameScreen.getPixels()) {
		closeDisplay();
		error("Out of memory for the screen buffers");
	}
	_gameOffsetX = (_screenWidth - _gameScreen.w) / 2;
	_gameOffsetY = (_screenHeight - _gameScreen.h) / 2;

	_mouseX = _screenWidth / 2;
	_mouseY = _screenHeight / 2;

	addFullDirty();
}

AmigaAGAGraphicsManager::~AmigaAGAGraphicsManager() {
	closeDisplay();
	_chunkyScreen.free();
	_overlay.free();
	_gameScreen.free();
}

bool AmigaAGAGraphicsManager::openDisplay() {
	const bool pal = (GfxBase->DisplayFlags & PAL) != 0;
	_screenWidth = 320;
	_screenHeight = pal ? 256 : 200;

	ULONG modeId = (pal ? PAL_MONITOR_ID : NTSC_MONITOR_ID) | LORES_KEY;
	if (ModeNotAvailable(modeId))
		modeId = LORES_KEY;

	// Screen shake (setShakePos): a bitmap of our own with kShakeRows more
	// rows than the screen, so that the screen can be scrolled up by that
	// much. amiga_hw_shake=0: Intuition's bitmap, and the shake is drawn.
	// Not on AROS: it shows our bitmap, but its ScrollVPort() takes no
	// notice of the RasInfo offsets, so there would be no shake at all.
	ConfMan.registerDefault("amiga_hw_shake", true);
	const bool aros = FindResident((CONST_STRPTR)"aros.library") != nullptr;
	struct BitMap *shakeBitmap = nullptr;
	if (ConfMan.getBool("amiga_hw_shake") && !aros)
		shakeBitmap = AllocBitMap(_screenWidth, _screenHeight + kShakeRows, 8, BMF_DISPLAYABLE | BMF_CLEAR, nullptr);

	// [0] is set below
	struct TagItem screenTags[] = {
		{ TAG_IGNORE, (ULONG)shakeBitmap },
		{ SA_Width, (ULONG)_screenWidth },
		{ SA_Height, (ULONG)_screenHeight },
		{ SA_Depth, 8 },
		{ SA_DisplayID, modeId },
		{ SA_Interleaved, FALSE },
		{ SA_Type, CUSTOMSCREEN },
		{ SA_Quiet, TRUE },
		{ SA_ShowTitle, FALSE },
		{ SA_Draggable, FALSE },
		{ SA_Exclusive, TRUE },
		{ SA_AutoScroll, FALSE },
		{ SA_Title, (ULONG)"ScummVM" },
		{ TAG_DONE, 0 }
	};

	amigaAGATrace("mode %08lx, shake bitmap %p%s", (unsigned long)modeId, (void *)shakeBitmap, aros ? " (AROS)" : "");
	struct Screen *screen = nullptr;
	if (shakeBitmap) {
		screenTags[0].ti_Tag = SA_BitMap;
		screen = OpenScreenTagList(nullptr, screenTags);
		// a system that opens the screen on a bitmap of its own all the
		// same: the plain screen
		if (screen && screen->RastPort.BitMap->Planes[0] != shakeBitmap->Planes[0]) {
			CloseScreen(screen);
			screen = nullptr;
		}
		if (!screen) {
			FreeBitMap(shakeBitmap);
			shakeBitmap = nullptr;
			screenTags[0].ti_Tag = TAG_IGNORE;
		}
	}
	if (!screen)
		screen = OpenScreenTagList(nullptr, screenTags);
	_shakeBitmap = shakeBitmap;
	if (!screen) {
		closeDisplay();
		return false;
	}

	// use the bitmap Intuition really shows: with SA_BitMap it is a struct
	// of its own with our planes, and a system may not take ours at all.
	// Interleaved: BytesPerRow is the modulo, Planes[] the first row of each
	// plane, so the c2p copes with either layout.
	struct BitMap *bitmap = screen->RastPort.BitMap;
	_bytesPerRow = bitmap->BytesPerRow;
	for (int i = 0; i < 8; ++i)
		_planes[i] = (byte *)bitmap->Planes[i];
	amigaAGATrace("screen %p: bitmap %p, depth %d, %d bytes per row, planes %p %p, flags %08lx", (void *)screen,
				  (void *)bitmap, (int)bitmap->Depth, _bytesPerRow, (void *)_planes[0], (void *)_planes[1],
				  (unsigned long)GetBitMapAttr(bitmap, BMA_FLAGS));
	_screen = screen;
	if (bitmap->Depth < 8 || !_planes[7]) {
		closeDisplay();
		return false;
	}

	struct TagItem windowTags[] = {
		{ WA_CustomScreen, (ULONG)screen },
		{ WA_Left, 0 },
		{ WA_Top, 0 },
		{ WA_Width, (ULONG)_screenWidth },
		{ WA_Height, (ULONG)_screenHeight },
		{ WA_Backdrop, TRUE },
		{ WA_Borderless, TRUE },
		{ WA_Activate, TRUE },
		{ WA_RMBTrap, TRUE },
		{ WA_ReportMouse, TRUE },
		{ WA_SimpleRefresh, TRUE },
		{ WA_NoCareRefresh, TRUE },
		{ WA_IDCMP, IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_DELTAMOVE |
					IDCMP_ACTIVEWINDOW | IDCMP_INACTIVEWINDOW },
		{ TAG_DONE, 0 }
	};

	struct Window *window = OpenWindowTagList(nullptr, windowTags);
	amigaAGATrace("OpenWindowTagList -> %p", (void *)window);
	if (!window) {
		closeDisplay();
		return false;
	}
	_window = window;

	ScreenToFront(screen);

	// blank pointer, cursor is drawn in software. 1 line sprite = 2 ctrl
	// words, 2 data, 2 end, in chip RAM
	_blankPointer = (uint16 *)AllocVec(6 * sizeof(uint16), MEMF_CHIP | MEMF_CLEAR);
	if (_blankPointer)
		SetPointer(window, (UWORD *)_blankPointer, 1, 1, 0, 0);

	_paletteDirty = true;
	return true;
}

void AmigaAGAGraphicsManager::closeDisplay() {
	if (_window) {
		ClearPointer((struct Window *)_window);
		CloseWindow((struct Window *)_window);
		_window = nullptr;
	}
	if (_screen) {
		CloseScreen((struct Screen *)_screen);
		_screen = nullptr;
	}
	if (_shakeBitmap) {
		FreeBitMap((struct BitMap *)_shakeBitmap);
		_shakeBitmap = nullptr;
	}
	if (_blankPointer) {
		FreeVec(_blankPointer);
		_blankPointer = nullptr;
	}
}

bool AmigaAGAGraphicsManager::hasFeature(OSystem::Feature f) const {
	return f == OSystem::kFeatureCursorPalette;
}

void AmigaAGAGraphicsManager::setFeatureState(OSystem::Feature f, bool enable) {
	if (f == OSystem::kFeatureCursorPalette && enable != _cursorPaletteEnabled) {
		_cursorPaletteEnabled = enable;
		_cursorColorMapDirty = true;
		addCursorDirty();
	}
}

bool AmigaAGAGraphicsManager::getFeatureState(OSystem::Feature f) const {
	return f == OSystem::kFeatureCursorPalette && _cursorPaletteEnabled;
}

void AmigaAGAGraphicsManager::initSize(uint width, uint height, const Graphics::PixelFormat *format) {
	if (format && !format->isCLUT8())
		warning("AmigaAGAGraphicsManager: only CLUT8 game screens are supported");

	_pendingWidth = width;
	_pendingHeight = height;
	if (!_inTransaction)
		endGFXTransaction();
}

void AmigaAGAGraphicsManager::beginGFXTransaction() {
	_inTransaction = true;
	_pendingWidth = _gameScreen.w;
	_pendingHeight = _gameScreen.h;
}

OSystem::TransactionError AmigaAGAGraphicsManager::endGFXTransaction() {
	_inTransaction = false;
	amigaAGATrace("endGFXTransaction %ux%u", _pendingWidth, _pendingHeight);

	if (_pendingWidth == 0 || _pendingHeight == 0)
		return OSystem::kTransactionSuccess;

	if ((int)_pendingWidth > _screenWidth || (int)_pendingHeight > _screenHeight) {
		warning("AmigaAGAGraphicsManager: %ux%u does not fit on a %dx%d screen",
				_pendingWidth, _pendingHeight, _screenWidth, _screenHeight);
		return OSystem::kTransactionSizeChangeFailed;
	}

	if ((int)_pendingWidth != _gameScreen.w || (int)_pendingHeight != _gameScreen.h) {
		// the new buffer first: out of memory leaves the old size in place
		Graphics::Surface fresh;
		fresh.create(_pendingWidth, _pendingHeight, Graphics::PixelFormat::createFormatCLUT8());
		if (!fresh.getPixels())
			return OSystem::kTransactionSizeChangeFailed;
		_gameScreen.free();
		_gameScreen = fresh;
		_gameOffsetX = (_screenWidth - _gameScreen.w) / 2;
		_gameOffsetY = (_screenHeight - _gameScreen.h) / 2;
		_screenChangeID++;
		addFullDirty();
	}

	return OSystem::kTransactionSuccess;
}

void AmigaAGAGraphicsManager::setPalette(const byte *colors, uint start, uint num) {
	assert(start + num <= 256);
	memcpy(_gamePalette + start * 3, colors, num * 3);

	for (uint i = start; i < start + num; ++i)
		_gameToOverlay[i] = rgbToRGB332(_gamePalette[i * 3], _gamePalette[i * 3 + 1], _gamePalette[i * 3 + 2]);

	if (!_overlayVisible)
		_paletteDirty = true;

	// the nearest colours of the cursor's palette may have changed
	_cursorColorMapDirty = true;
	if (_cursorPaletteEnabled || _overlayVisible)
		addCursorDirty();
}

void AmigaAGAGraphicsManager::grabPalette(byte *colors, uint start, uint num) const {
	assert(start + num <= 256);
	memcpy(colors, _gamePalette + start * 3, num * 3);
}

void AmigaAGAGraphicsManager::copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) {
	const byte *src = (const byte *)buf;

	if (x < 0) { w += x; src -= x; x = 0; }
	if (y < 0) { h += y; src -= y * pitch; y = 0; }
	if (x + w > _gameScreen.w) w = _gameScreen.w - x;
	if (y + h > _gameScreen.h) h = _gameScreen.h - y;
	if (w <= 0 || h <= 0)
		return;

	s_copyCalls++;
	s_copyBytes += w * h;
	s_copyRows += h;
	byte *dst = (byte *)_gameScreen.getBasePtr(x, y);

	// overlay up or full refresh pending, nothing to track
	if (_overlayVisible || _fullDirty) {
		if (w == pitch && w == _gameScreen.pitch) {
			memcpy(dst, src, w * h);
		} else {
			for (int i = 0; i < h; ++i) {
				memcpy(dst, src, w);
				dst += _gameScreen.pitch;
				src += pitch;
			}
		}
		return;
	}

	// per tile column, only mark tiles that really changed: comparing in fast
	// RAM is cheap next to a c2p of a tile that didn't change (big win for
	// SMUSH and engines redrawing the same strips). The chunks (one per tile
	// column, or off screen) are the same for every row.
	const int offX = _gameOffsetX + _shakeX;
	const int offY = _gameOffsetY + _shakeY;
	AmigaAGACopyChunk chunks[kMaxTileCols + 2];
	int numChunks = 0;
	for (int gx = x; gx < x + w;) {
		const int sx = gx + offX;
		int chunkEnd;
		int col = -1;
		if (sx < 0) {
			chunkEnd = MIN(x + w, -offX);
		} else if (sx >= _screenWidth) {
			chunkEnd = x + w;
		} else {
			col = sx / kTileW;
			chunkEnd = MIN(x + w, (col + 1) * kTileW - offX);
		}
		chunks[numChunks].off = gx - x;
		chunks[numChunks].len = chunkEnd - gx;
		chunks[numChunks].col = col;
		numChunks++;
		gx = chunkEnd;
	}

	// rows shaken off the screen are just copied
	const int first = MAX(0, -(y + offY));
	const int end = MIN(h, _screenHeight - (y + offY));
	for (int row = 0; row < h; ++row) {
		if (row == first && end > first) {
			const int sy = y + row + offY;
			if (amigaCopyRectTiles_020(dst + row * _gameScreen.pitch, src + row * pitch, _gameScreen.pitch, pitch,
									   end - first, chunks, numChunks, _dirtyTiles[sy / kTileH], sy % kTileH, kTileH,
									   kMaxTileCols))
				_anyDirty = true;
			row = end - 1;
			continue;
		}
		memcpy(dst + row * _gameScreen.pitch, src + row * pitch, w);
	}
}

Graphics::Surface *AmigaAGAGraphicsManager::lockScreen() {
	return &_gameScreen;
}

void AmigaAGAGraphicsManager::unlockScreen() {
	addDirtyGameRect(0, 0, _gameScreen.w, _gameScreen.h);
}

void AmigaAGAGraphicsManager::fillScreen(uint32 col) {
	_gameScreen.fillRect(Common::Rect(_gameScreen.w, _gameScreen.h), col);
	addDirtyGameRect(0, 0, _gameScreen.w, _gameScreen.h);
}

void AmigaAGAGraphicsManager::fillScreen(const Common::Rect &r, uint32 col) {
	Common::Rect clipped(r);
	clipped.clip(Common::Rect(_gameScreen.w, _gameScreen.h));
	if (clipped.isEmpty())
		return;
	_gameScreen.fillRect(clipped, col);
	addDirtyGameRect(clipped.left, clipped.top, clipped.width(), clipped.height());
}

// Drawing the shake means a c2p of the whole screen at every step, about
// 150 ms on a 68020. When the picture goes up by a few rows and not sideways
// (what SCUMM does: 1 to 3 rows) the screen is scrolled instead, which costs
// no drawing at all; any other shake is drawn as before.
void AmigaAGAGraphicsManager::setShakePos(int shakeXOffset, int shakeYOffset) {
	if (shakeXOffset != _wantedShakeX || shakeYOffset != _wantedShakeY) {
		static uint32 s_shakes = 0;
		if (++s_shakes <= 10 || (s_shakes % 100) == 0)
			amigaAGATrace("setShakePos #%u: %d,%d", (unsigned)s_shakes, shakeXOffset, shakeYOffset);
		_wantedShakeX = shakeXOffset;
		_wantedShakeY = shakeYOffset;
		splitShake();
	}
}

// The wanted shake as a scroll of the screen (_hwShakeY, shown by the next
// updateScreen()) or as an offset of the drawn game (_shakeX, _shakeY).
void AmigaAGAGraphicsManager::splitShake() {
	int drawnX = _wantedShakeX, drawnY = _wantedShakeY;
	_hwShakeY = 0;
	if (_shakeBitmap && drawnX == 0 && drawnY < 0 && drawnY >= -kShakeRows) {
		_hwShakeY = drawnY;
		drawnY = 0;
	}
	if (drawnX != _shakeX || drawnY != _shakeY) {
		_shakeX = drawnX;
		_shakeY = drawnY;
		if (!_overlayVisible)
			addFullDirty();
	}
}

// Scrolls the screen to where the shake wants it; the overlay is not shaken.
// ScrollVPort() only rewrites the bitplane pointers in the copper list.
void AmigaAGAGraphicsManager::applyHardwareShake() {
	const int wanted = _overlayVisible ? 0 : _hwShakeY;
	if (wanted == _hwShakeShown)
		return;

	struct ViewPort *vp = &((struct Screen *)_screen)->ViewPort;
	vp->RasInfo->RyOffset = -wanted;
	ScrollVPort(vp);
	_hwShakeShown = wanted;
}

void AmigaAGAGraphicsManager::updateScreen() {
	if (!_screen)
		return;

	static uint32 s_frames = 0;
	static uint32 s_lastFrameEnd = 0;
	const uint32 frameStart = gDebugLevel > 0 ? g_system->getMillis() : 0;
	if (gDebugLevel > 0 && s_copyBytes >= 20000) {
		static uint32 s_heavy = 0;
		if (++s_heavy <= 40 || (s_heavy % 50) == 0)
			amigaAGATrace("heavy frame: %u copy calls, %u rows, %u bytes, %u ms since last frame",
						  (unsigned)s_copyCalls, (unsigned)s_copyRows, (unsigned)s_copyBytes,
						  (unsigned)(frameStart - s_lastFrameEnd));
	}
	s_copyCalls = s_copyRows = s_copyBytes = 0;
	if (++s_frames == 1 || (s_frames % 100) == 0) {
		amigaAGATrace("updateScreen #%u (overlay %d, dirty %u, full %d, front screen %s, active window %s)",
					  (unsigned)s_frames, _overlayVisible, (unsigned)_anyDirty, _fullDirty,
					  IntuitionBase->FirstScreen == (struct Screen *)_screen ? "ours" : "OTHER",
					  IntuitionBase->ActiveWindow == (struct Window *)_window ? "ours" : "OTHER");
	}
	if (s_frames == 1) {
		// AROS: console output after OpenScreen can bring the WB back to
		// front. Our window also has to be active for the blank pointer.
		ScreenToFront((struct Screen *)_screen);
		ActivateWindow((struct Window *)_window);
	}
	// (bring-up check, three whole screens to add up: high debug levels only)
	if (gDebugLevel >= 5 && s_frames % 200 == 1) {
		uint32 sumGame = 0, sumChunky = 0, sumPlane = 0, sumPal = 0;
		const byte *g = (const byte *)_gameScreen.getPixels();
		for (int i = 0; i < _gameScreen.w * _gameScreen.h; ++i) sumGame += g[i];
		const byte *c = (const byte *)_chunkyScreen.getPixels();
		for (int i = 0; i < _chunkyScreen.w * _chunkyScreen.h; ++i) sumChunky += c[i];
		for (int i = 0; i < _bytesPerRow * _screenHeight; ++i) sumPlane += _planes[0][i];
		for (int i = 0; i < 256 * 3; ++i) sumPal += _gamePalette[i];
		ULONG rgb[3 * 4];
		GetRGB32(((struct Screen *)_screen)->ViewPort.ColorMap, 1, 4, rgb);
		amigaAGATrace("hw colours 1..4: %08lx %08lx %08lx | %08lx %08lx %08lx | game pal 1: %d %d %d, front %s",
					  (unsigned long)rgb[0], (unsigned long)rgb[1], (unsigned long)rgb[2],
					  (unsigned long)rgb[3], (unsigned long)rgb[4], (unsigned long)rgb[5],
					  _gamePalette[3], _gamePalette[4], _gamePalette[5],
					  IntuitionBase->FirstScreen == (struct Screen *)_screen ? "ours" : "OTHER");
		amigaAGATrace("checksums: game %lu chunky %lu plane0 %lu palette %lu, cursor %dx%d visible %d",
					  (unsigned long)sumGame, (unsigned long)sumChunky, (unsigned long)sumPlane,
					  (unsigned long)sumPal, _cursorW, _cursorH, _cursorVisible);
	}

	applyHardwareShake();

	if (_cursorColorMapDirty && _cursorVisible)
		updateCursorColorMap();

	// cursor moved, redraw old and new spot
	const Common::Rect cursorRect = getCursorScreenRect();
	if (cursorRect != _lastCursorRect) {
		addDirtyRect(_lastCursorRect);
		addDirtyRect(cursorRect);
		_lastCursorRect = cursorRect;
	}

	Common::Array<Common::Rect> rects;
	collectDirtyRects(rects);

	// timing only for the trace log
	const bool timing = gDebugLevel > 0;
	uint32 tCompose = 0, tC2P = 0, area = 0;
	const int gameLeft = _gameOffsetX + _shakeX;
	const int gameTop = _gameOffsetY + _shakeY;
	for (uint i = 0; i < rects.size(); ++i) {
		const Common::Rect &r = rects[i];
		// 32 lines at a time, polled audio gets serviced in between
		for (int top = r.top; top < r.bottom; top += 32) {
			const Common::Rect block(r.left, top, r.right, MIN<int>(r.bottom, top + 32));
			const uint32 t0 = timing ? g_system->getMillis() : 0;
			uint32 t1;
			if (!_overlayVisible && !block.intersects(cursorRect) &&
				block.left >= gameLeft && block.right <= gameLeft + _gameScreen.w &&
				block.top >= gameTop && block.bottom <= gameTop + _gameScreen.h) {
				// all game, no cursor, c2p straight from the game buffer
				// (saves copying every pixel)
				t1 = t0;
				AmigaAGA::c2pBlock((const byte *)_gameScreen.getBasePtr(block.left - gameLeft, block.top - gameTop),
								   _gameScreen.pitch, _planes, _bytesPerRow,
								   block.left, block.top, block.width(), block.height());
			} else {
				composeRect(block);
				t1 = timing ? g_system->getMillis() : 0;
				AmigaAGA::c2pRect((const byte *)_chunkyScreen.getPixels(), _chunkyScreen.pitch,
								  _planes, _bytesPerRow, block.left, block.top, block.width(), block.height());
			}
			if (timing) {
				tCompose += t1 - t0;
				tC2P += g_system->getMillis() - t1;
			}
			if (g_amigaAGASystem)
				g_amigaAGASystem->update();
		}
		area += r.width() * r.height();
	}
	if (timing && area >= 40000) {
		static uint32 s_bigUpdates = 0;
		if (++s_bigUpdates <= 10)
			amigaAGATrace("big update: %u pixels in %u rects, compose %u ms, c2p %u ms", (unsigned)area,
						  (unsigned)rects.size(), (unsigned)tCompose, (unsigned)tC2P);
	}

	if (_paletteDirty)
		loadHardwarePalette();

	if (gDebugLevel > 0)
		s_lastFrameEnd = g_system->getMillis();

	if (g_amigaAGASystem)
		g_amigaAGASystem->update();
}

void AmigaAGAGraphicsManager::showOverlay(bool inGUI) {
	if (_overlayVisible)
		return;

	_overlayVisible = true;
	_cursorColorMapDirty = true;
	_paletteDirty = true;
	addFullDirty();
}

void AmigaAGAGraphicsManager::hideOverlay() {
	if (!_overlayVisible)
		return;

	_overlayVisible = false;
	_cursorColorMapDirty = true;
	_paletteDirty = true;

	// clamp the mouse back into the game area
	moveMouse(0, 0);
	addFullDirty();
}

Graphics::PixelFormat AmigaAGAGraphicsManager::getOverlayFormat() const {
	return kOverlayFormat;
}

void AmigaAGAGraphicsManager::clearOverlay() {
	// game screen in RGB332 as the GUI background
	_overlay.fillRect(Common::Rect(_overlay.w, _overlay.h), 0);

	for (int y = 0; y < _gameScreen.h; ++y) {
		const int oy = y + _gameOffsetY;
		if (oy < 0 || oy >= _overlay.h)
			continue;
		const byte *src = (const byte *)_gameScreen.getBasePtr(0, y);
		byte *dst = (byte *)_overlay.getBasePtr(_gameOffsetX, oy);
		for (int x = 0; x < _gameScreen.w; ++x)
			dst[x] = _gameToOverlay[src[x]];
	}

	if (_overlayVisible)
		addFullDirty();
}

void AmigaAGAGraphicsManager::grabOverlay(Graphics::Surface &surface) const {
	const int w = MIN<int>(surface.w, _overlay.w);
	const int h = MIN<int>(surface.h, _overlay.h);
	for (int y = 0; y < h; ++y)
		memcpy(surface.getBasePtr(0, y), _overlay.getBasePtr(0, y), w);
}

void AmigaAGAGraphicsManager::copyRectToOverlay(const void *buf, int pitch, int x, int y, int w, int h) {
	const byte *src = (const byte *)buf;

	if (x < 0) { w += x; src -= x; x = 0; }
	if (y < 0) { h += y; src -= y * pitch; y = 0; }
	if (x + w > _overlay.w) w = _overlay.w - x;
	if (y + h > _overlay.h) h = _overlay.h - y;
	if (w <= 0 || h <= 0)
		return;

	byte *dst = (byte *)_overlay.getBasePtr(x, y);
	for (int i = 0; i < h; ++i) {
		memcpy(dst, src, w);
		dst += _overlay.pitch;
		src += pitch;
	}

	if (_overlayVisible)
		addDirtyRect(Common::Rect(x, y, x + w, y + h));
}

void AmigaAGAGraphicsManager::setCursorPalette(const byte *colors, uint start, uint num) {
	assert(start + num <= 256);
	memcpy(_cursorPalette + start * 3, colors, num * 3);
	_cursorPaletteEnabled = true;
	_cursorColorMapDirty = true;
	addCursorDirty();
}

void AmigaAGAGraphicsManager::addCursorDirty() {
	addDirtyRect(_lastCursorRect);
}

void AmigaAGAGraphicsManager::updateCursorColorMap() {
	_cursorColorMapDirty = false;
	for (int i = 0; i < 256; ++i)
		_cursorColorMap[i] = i;

	if (_overlayVisible) {
		// RGB332 overlay: an 8-bit cursor gets the overlay value of its colour
		if (_cursorIsOverlayFormat)
			return;
		for (int i = 0; i < 256; ++i) {
			const byte *p = _cursorPaletteEnabled ? _cursorPalette + i * 3 : _gamePalette + i * 3;
			_cursorColorMap[i] = rgbToRGB332(p[0], p[1], p[2]);
		}
		return;
	}

	if (!_cursorPaletteEnabled)
		return;

	// only the colours the cursor uses: two for most games
	bool used[256];
	memset(used, 0, sizeof(used));
	const byte *data = _cursorData.data();
	for (uint i = 0; i < _cursorData.size(); ++i)
		used[data[i]] = true;
	used[(byte)_cursorKeyColor] = false;

	for (int i = 0; i < 256; ++i) {
		if (!used[i])
			continue;
		const int r = _cursorPalette[i * 3], g = _cursorPalette[i * 3 + 1], b = _cursorPalette[i * 3 + 2];
		const byte *same = _gamePalette + i * 3;
		if (same[0] == r && same[1] == g && same[2] == b)
			continue;	// a cursor palette copied from the game's (SCI, Draci, Hugo)
		int best = 0;
		int bestDist = 0x7FFFFFFF;
		const byte *p = _gamePalette;
		for (int j = 0; j < 256; ++j, p += 3) {
			const int dr = p[0] - r, dg = p[1] - g, db = p[2] - b;
			const int dist = dr * dr * 3 + dg * dg * 4 + db * db * 2;
			if (dist < bestDist) {
				bestDist = dist;
				best = j;
				if (dist == 0)
					break;
			}
		}
		_cursorColorMap[i] = best;
	}
}

bool AmigaAGAGraphicsManager::showMouse(bool visible) {
	const bool last = _cursorVisible;
	_cursorVisible = visible;
	return last;
}

void AmigaAGAGraphicsManager::warpMouse(int x, int y) {
	if (_overlayVisible) {
		_mouseX = x;
		_mouseY = y;
	} else {
		_mouseX = x + _gameOffsetX;
		_mouseY = y + _gameOffsetY;
	}
	moveMouse(0, 0);
}

void AmigaAGAGraphicsManager::setMouseCursor(const void *buf, uint w, uint h, int hotspotX, int hotspotY,
											 uint32 keycolor, const Graphics::PixelFormat *format,
											 const byte *mask, frac_t scaleX, frac_t scaleY) {
	if (format && format->bytesPerPixel != 1) {
		warning("AmigaAGAGraphicsManager: unsupported cursor format");
		return;
	}

	_cursorW = w;
	_cursorH = h;
	_cursorHotspotX = hotspotX;
	_cursorHotspotY = hotspotY;
	_cursorKeyColor = keycolor & 0xFF;
	_cursorIsOverlayFormat = format && !format->isCLUT8();
	_cursorData.resize(w * h);
	if (w && h)
		memcpy(_cursorData.data(), buf, w * h);
	_cursorColorMapDirty = true;

	addDirtyRect(_lastCursorRect);
	_lastCursorRect = Common::Rect();
}

void AmigaAGAGraphicsManager::moveMouse(int dx, int dy) {
	_mouseX += dx;
	_mouseY += dy;

	int minX = 0, minY = 0, maxX = _screenWidth - 1, maxY = _screenHeight - 1;
	if (!_overlayVisible) {
		minX = _gameOffsetX;
		minY = _gameOffsetY;
		maxX = _gameOffsetX + _gameScreen.w - 1;
		maxY = _gameOffsetY + _gameScreen.h - 1;
	}
	_mouseX = CLIP(_mouseX, minX, maxX);
	_mouseY = CLIP(_mouseY, minY, maxY);
}

Common::Point AmigaAGAGraphicsManager::getMousePosition() const {
	if (_overlayVisible)
		return Common::Point(_mouseX, _mouseY);
	return Common::Point(_mouseX - _gameOffsetX, _mouseY - _gameOffsetY);
}

Common::Rect AmigaAGAGraphicsManager::getCursorScreenRect() const {
	if (!_cursorVisible || _cursorW == 0 || _cursorH == 0)
		return Common::Rect();

	Common::Rect r(_mouseX - _cursorHotspotX, _mouseY - _cursorHotspotY,
				   _mouseX - _cursorHotspotX + _cursorW, _mouseY - _cursorHotspotY + _cursorH);
	r.clip(Common::Rect(_screenWidth, _screenHeight));
	return r;
}

void AmigaAGAGraphicsManager::addFullDirty() {
	_fullDirty = true;
	_bordersDirty = true;
}

void AmigaAGAGraphicsManager::addDirtyGameRect(int x, int y, int w, int h) {
	if (_overlayVisible)
		return;	// overlay covers everything
	addDirtyRect(Common::Rect(x + _gameOffsetX + _shakeX, y + _gameOffsetY + _shakeY,
							  x + _gameOffsetX + _shakeX + w, y + _gameOffsetY + _shakeY + h));
}

void AmigaAGAGraphicsManager::addDirtyRect(const Common::Rect &rect) {
	if (_fullDirty || rect.isEmpty())
		return;

	Common::Rect r(rect);
	r.clip(Common::Rect(_screenWidth, _screenHeight));
	if (r.isEmpty())
		return;

	const int c0 = r.left / kTileW, c1 = (r.right - 1) / kTileW;
	const int t0 = r.top / kTileH, t1 = (r.bottom - 1) / kTileH;
	for (int t = t0; t <= t1; ++t)
		memset(&_dirtyTiles[t][c0], 1, c1 - c0 + 1);
	_anyDirty = true;
}

void AmigaAGAGraphicsManager::collectDirtyRects(Common::Array<Common::Rect> &rects) {
	const int cols = _screenWidth / kTileW;
	const int rows = (_screenHeight + kTileH - 1) / kTileH;

	if (_fullDirty) {
		_fullDirty = false;
		if (_overlayVisible || _bordersDirty) {
			rects.push_back(Common::Rect(_screenWidth, _screenHeight));
			_bordersDirty = false;
		} else {
			// borders never change in game mode, redo the game area only
			const int left = (_gameOffsetX + _shakeX) & ~(kTileW - 1);
			const int right = MIN<int>(_screenWidth, (_gameOffsetX + _shakeX + _gameScreen.w + kTileW - 1) & ~(kTileW - 1));
			const int top = MAX<int>(0, _gameOffsetY + _shakeY);
			const int bottom = MIN<int>(_screenHeight, _gameOffsetY + _shakeY + _gameScreen.h);
			if (left < right && top < bottom)
				rects.push_back(Common::Rect(left, top, right, bottom));
		}
		memset(_dirtyTiles, 0, sizeof(_dirtyTiles));
		_anyDirty = false;
		return;
	}

	if (!_anyDirty)
		return;

	// runs of dirty tiles per row, stacked onto an identical run above
	for (int t = 0; t < rows; ++t) {
		int c = 0;
		while (c < cols) {
			if (!_dirtyTiles[t][c]) {
				++c;
				continue;
			}
			int e = c;
			while (e < cols && _dirtyTiles[t][e])
				++e;

			const int top = t * kTileH;
			const int bottom = MIN<int>(_screenHeight, top + kTileH);
			Common::Rect run(c * kTileW, top, e * kTileW, bottom);
			bool merged = false;
			for (uint i = 0; i < rects.size(); ++i) {
				Common::Rect &prev = rects[i];
				if (prev.left == run.left && prev.right == run.right && prev.bottom == run.top) {
					prev.bottom = run.bottom;
					merged = true;
					break;
				}
			}
			if (!merged)
				rects.push_back(run);
			c = e;
		}
	}

	memset(_dirtyTiles, 0, sizeof(_dirtyTiles));
	_anyDirty = false;
}

void AmigaAGAGraphicsManager::composeRect(const Common::Rect &r) {
	const int w = r.width();

	// overlay, or game + colour 0 borders
	if (_overlayVisible) {
		for (int y = r.top; y < r.bottom; ++y)
			memcpy(_chunkyScreen.getBasePtr(r.left, y), _overlay.getBasePtr(r.left, y), w);
	} else {
		const int gameLeft = _gameOffsetX + _shakeX;
		const int gameTop = _gameOffsetY + _shakeY;
		const int gx0 = MAX<int>(r.left, gameLeft);
		const int gx1 = MIN<int>(r.right, gameLeft + _gameScreen.w);

		for (int y = r.top; y < r.bottom; ++y) {
			byte *dst = (byte *)_chunkyScreen.getBasePtr(r.left, y);
			const int gy = y - gameTop;
			if (gy < 0 || gy >= _gameScreen.h || gx0 >= gx1) {
				memset(dst, 0, w);
				continue;
			}
			if (gx0 > r.left)
				memset(dst, 0, gx0 - r.left);
			memcpy(dst + (gx0 - r.left), _gameScreen.getBasePtr(gx0 - gameLeft, gy), gx1 - gx0);
			if (gx1 < r.right)
				memset(dst + (gx1 - r.left), 0, r.right - gx1);
		}
	}

	// cursor on top
	Common::Rect cr = getCursorScreenRect();
	cr.clip(r);
	if (cr.isEmpty())
		return;

	const int cx0 = _mouseX - _cursorHotspotX;
	const int cy0 = _mouseY - _cursorHotspotY;
	const byte key = (byte)_cursorKeyColor;

	for (int y = cr.top; y < cr.bottom; ++y) {
		const byte *src = _cursorData.data() + (y - cy0) * _cursorW + (cr.left - cx0);
		byte *dst = (byte *)_chunkyScreen.getBasePtr(cr.left, y);
		for (int x = cr.left; x < cr.right; ++x, ++src, ++dst) {
			const byte c = *src;
			if (c != key)
				*dst = _cursorColorMap[c];
		}
	}
}

void AmigaAGAGraphicsManager::loadHardwarePalette() {
	// LoadRGB32: count << 16 | first, 32 bits per gun, 0 terminated
	static ULONG table[1 + 256 * 3 + 1];
	const byte *pal = _overlayVisible ? _overlayPalette : _gamePalette;

	table[0] = (256UL << 16) | 0;
	for (int i = 0; i < 256 * 3; ++i)
		table[1 + i] = (ULONG)pal[i] * 0x01010101UL;
	table[1 + 256 * 3] = 0;

	LoadRGB32(&((struct Screen *)_screen)->ViewPort, table);
	_paletteDirty = false;
}
