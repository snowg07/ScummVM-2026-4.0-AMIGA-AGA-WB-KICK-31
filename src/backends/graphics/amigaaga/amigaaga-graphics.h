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

/*
 * AGA, no RTG. One 8 plane LORES screen (320x256 PAL, 320x200 NTSC) for the
 * whole session, games up to 320x256 centred on it, GUI overlay full screen.
 * All drawing is chunky in fast RAM. In updateScreen() dirty tiles are c2p'd
 * straight from the game buffer, or composed first (overlay, soft cursor)
 * into the chunky screen copy.
 * Overlay is 8 bit RGB332 through a fixed palette.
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
	void setCursorPalette(const byte *colors, uint start, uint num) override;

	// for the event source

	// struct Window *, the one with the IDCMP port
	void *getWindow() const { return _window; }
	// relative, in screen pixels
	void moveMouse(int dx, int dy);
	// game or overlay coordinates, whichever is up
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

	// void * keeps the NDK headers out of here
	void *_screen = nullptr;	// struct Screen *
	void *_window = nullptr;	// struct Window *
	uint16 *_blankPointer = nullptr;	// chip RAM sprite data
	byte *_planes[8];
	int _bytesPerRow = 0;
	int _screenWidth = 320;
	int _screenHeight = 256;

	// chunky, fast RAM
	Graphics::Surface _chunkyScreen;	// what is on screen
	Graphics::Surface _gameScreen;		// CLUT8 game frame buffer
	Graphics::Surface _overlay;			// RGB332 GUI overlay

	int _gameOffsetX = 0;
	int _gameOffsetY = 0;
	// the part of the shake that is drawn (the game is that far off its place)
	int _shakeX = 0;
	int _shakeY = 0;

	// Screen shake by scrolling the screen, see setShakePos(). The screen's
	// bitmap is ours and has kShakeRows black rows below the displayed ones:
	// those are what comes up at the bottom when the picture goes up.
	enum { kShakeRows = 8 };
	void *_shakeBitmap = nullptr;	// struct BitMap *, null: the shake is drawn
	int _wantedShakeX = 0;		// what the engine asked for
	int _wantedShakeY = 0;
	int _hwShakeY = 0;			// the part done by scrolling, 0 or negative
	int _hwShakeShown = 0;		// where the screen is now
	void splitShake();
	void applyHardwareShake();

	// size change pending in a transaction
	bool _inTransaction = false;
	uint _pendingWidth = 0;
	uint _pendingHeight = 0;
	int _screenChangeID = 0;

	byte _gamePalette[256 * 3];
	byte _overlayPalette[256 * 3];
	byte _gameToOverlay[256];	// game colour index -> nearest RGB332 value
	bool _paletteDirty = true;
	bool _overlayVisible = false;

	// software cursor
	Common::Array<byte> _cursorData;
	int _cursorW = 0;
	int _cursorH = 0;
	int _cursorHotspotX = 0;
	int _cursorHotspotY = 0;
	uint32 _cursorKeyColor = 0;
	bool _cursorIsOverlayFormat = false;
	bool _cursorVisible = false;
	// The cursor's own colours (OSystem::kFeatureCursorPalette): Simon the
	// Sorcerer, for one, draws its pointer with colours 0 and 1 and gives them
	// as black and white. The screen has one palette, the game's, so each
	// colour of the cursor is drawn with the nearest colour of the screen.
	byte _cursorPalette[256 * 3];
	bool _cursorPaletteEnabled = false;
	byte _cursorColorMap[256];	// cursor colour -> colour on the screen
	bool _cursorColorMapDirty = true;
	void updateCursorColorMap();
	int _mouseX = 0;	// screen coordinates
	int _mouseY = 0;
	Common::Rect _lastCursorRect;

	// dirty tiles, 32x8 = c2p granularity, screen coords. A rect list would
	// overflow into full screen updates, this can't.
	enum { kTileW = 32, kTileH = 8, kMaxTileCols = 320 / kTileW, kMaxTileRows = 256 / kTileH };
	byte _dirtyTiles[kMaxTileRows][kMaxTileCols];
	bool _anyDirty = false;
	bool _fullDirty = true;
	bool _bordersDirty = true;
};

#endif
