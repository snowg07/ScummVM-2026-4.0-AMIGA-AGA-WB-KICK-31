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


#ifndef BACKENDS_GRAPHICS_AMIGAAGA_H
#define BACKENDS_GRAPHICS_AMIGAAGA_H

#include "backends/graphics/graphics.h"
#include "common/array.h"
#include "common/rect.h"
#include "graphics/pixelformat.h"
#include "graphics/surface.h"

/**
 * Graphics manager for AGA chipset Amigas (no RTG).
 *
 * One 8-bitplane LORES Intuition screen (320x256 PAL / 320x200 NTSC) is
 * opened for the whole session; games up to 320x256 are centred on it and
 * the GUI overlay covers it entirely. All drawing happens in chunky buffers
 * in fast RAM; dirty rectangles are composed (game or overlay + software
 * mouse cursor) into a chunky "screen" buffer and converted to planar on
 * updateScreen().
 *
 * The overlay is 1 byte per pixel in RGB332, shown through a fixed
 * 256 colour palette.
 */
class AmigaAGAGraphicsManager : public GraphicsManager {
public:
	AmigaAGAGraphicsManager();
	virtual ~AmigaAGAGraphicsManager();

	bool hasFeature(OSystem::Feature f) const override;
	void setFeatureState(OSystem::Feature f, bool enable) override;
	bool getFeatureState(OSystem::Feature f) const override;

	void initSize(uint width, uint height, const Graphics::PixelFormat *format = nullptr) override;
	int getScreenChangeID() const override { return _screenChangeID; }

	void beginGFXTransaction() override;
	OSystem::TransactionError endGFXTransaction() override;

	int16 getHeight() const override { return _gameScreen.h; }
	int16 getWidth() const override { return _gameScreen.w; }

	void setPalette(const byte *colors, uint start, uint num) override;
	void grabPalette(byte *colors, uint start, uint num) const override;

	void copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) override;
	Graphics::Surface *lockScreen() override;
	void unlockScreen() override;
	void fillScreen(uint32 col) override;
	void fillScreen(const Common::Rect &r, uint32 col) override;
	void updateScreen() override;
	void setShakePos(int shakeXOffset, int shakeYOffset) override;
	void setFocusRectangle(const Common::Rect &rect) override {}
	void clearFocusRectangle() override {}

	void showOverlay(bool inGUI) override;
	void hideOverlay() override;
	bool isOverlayVisible() const override { return _overlayVisible; }
	Graphics::PixelFormat getOverlayFormat() const override;
	void clearOverlay() override;
	void grabOverlay(Graphics::Surface &surface) const override;
	void copyRectToOverlay(const void *buf, int pitch, int x, int y, int w, int h) override;
	int16 getOverlayHeight() const override { return _overlay.h; }
	int16 getOverlayWidth() const override { return _overlay.w; }

	bool showMouse(bool visible) override;
	void warpMouse(int x, int y) override;
	void setMouseCursor(const void *buf, uint w, uint h, int hotspotX, int hotspotY, uint32 keycolor,
						const Graphics::PixelFormat *format, const byte *mask, frac_t scaleX, frac_t scaleY) override;
	void setCursorPalette(const byte *colors, uint start, uint num) override {}

	// Interface for the event source

	/** The Intuition window (struct Window *) receiving the input events. */
	void *getWindow() const { return _window; }
	/** Moves the mouse by a relative amount (in screen pixels). */
	void moveMouse(int dx, int dy);
	/** Mouse position in the current coordinate space (game or overlay). */
	Common::Point getMousePosition() const;

private:
	bool openDisplay();
	void closeDisplay();

	void addDirtyRect(const Common::Rect &r);
	void collectDirtyRects(Common::Array<Common::Rect> &rects);
	void addDirtyGameRect(int x, int y, int w, int h);
	void addFullDirty();
	void addCursorDirty();
	Common::Rect getCursorScreenRect() const;

	void composeRect(const Common::Rect &r);
	void loadHardwarePalette();
	void updateGameToOverlayColors();

	// Intuition / graphics objects (opaque here to keep NDK headers out)
	void *_screen = nullptr;	// struct Screen *
	void *_window = nullptr;	// struct Window *
	uint16 *_blankPointer = nullptr;	// chip RAM sprite data
	byte *_planes[8];
	int _bytesPerRow = 0;
	int _screenWidth = 320;
	int _screenHeight = 256;

	// Chunky buffers (fast RAM)
	Graphics::Surface _chunkyScreen;	// what is on screen
	Graphics::Surface _gameScreen;		// CLUT8 game frame buffer
	Graphics::Surface _overlay;			// RGB332 GUI overlay

	int _gameOffsetX = 0;
	int _gameOffsetY = 0;
	int _shakeX = 0;
	int _shakeY = 0;

	// Pending size change (transactions)
	bool _inTransaction = false;
	uint _pendingWidth = 0;
	uint _pendingHeight = 0;
	int _screenChangeID = 0;

	// Palettes
	byte _gamePalette[256 * 3];
	byte _overlayPalette[256 * 3];
	byte _gameToOverlay[256];	// game colour index -> nearest RGB332 value
	bool _paletteDirty = true;
	bool _overlayVisible = false;

	// Mouse cursor (software sprite)
	Common::Array<byte> _cursorData;
	int _cursorW = 0;
	int _cursorH = 0;
	int _cursorHotspotX = 0;
	int _cursorHotspotY = 0;
	uint32 _cursorKeyColor = 0;
	bool _cursorIsOverlayFormat = false;
	bool _cursorVisible = false;
	int _mouseX = 0;	// screen coordinates
	int _mouseY = 0;
	Common::Rect _lastCursorRect;

	// Dirty tiles (32 x 8 pixels, the c2p granularity) in screen coordinates:
	// unlike a rectangle list this never overflows into full screen updates
	enum { kTileW = 32, kTileH = 8, kMaxTileCols = 320 / kTileW, kMaxTileRows = 256 / kTileH };
	byte _dirtyTiles[kMaxTileRows][kMaxTileCols];
	bool _anyDirty = false;
	bool _fullDirty = true;
	bool _bordersDirty = true;
};

#endif
