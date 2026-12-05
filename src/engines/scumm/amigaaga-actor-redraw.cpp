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

/*
 * Partial actor redraw for the classic costumes of SCUMM v6.
 *
 * The stock code redraws, in every frame, each actor that shares an 8 pixel
 * strip with another actor: background back under all of it, then the whole
 * costume again. Six actors standing side by side are six full redraws per
 * frame even when only one mouth moves, and on a 68020 that is most of the
 * frame time.
 *
 * Here a frame only redoes the strips where something changed:
 *  - the strips of the actors that changed (moved, new frame, new scale,
 *    palette... or flagged by the engine), where they were and where they
 *    are going to be drawn (found with a dry run of the costume code);
 *  - the strips where an object or the background changed.
 * In those strips the background is restored under every actor and all of
 * them are drawn again in the usual order, clipped to the strips. Nothing
 * else is touched. The screen ends up exactly as with the stock code, down
 * to its quirks: an actor that shared no strip with anything is still left
 * alone for one frame when another one is drawn over it.
 *
 * The stock redraw also repairs, as a side effect, whatever else was written
 * over those actors (text, boxes) and follows changes that reach no actor
 * field (shadow table, draw order, camera). Those are looked for one by one,
 * see amigaPlanActorRedraw() and amigaCheckActorOrder(); in doubt the actor
 * gets its stock redraw, which is always right.
 *
 * amiga_actor_redraw in scummvm.ini: 1 (default) on, 0 stock code, 2 on and
 * every frame checked against a stock redraw (slow, differences go to the
 * log).
 */

#include "common/scummsys.h"

#ifdef AMIGAAGA

#include "common/config-manager.h"
#include "common/system.h"

#include "scumm/actor.h"
#include "scumm/base-costume.h"
#include "scumm/boxes.h"
#include "scumm/gfx.h"
#include "scumm/object.h"
#include "scumm/scumm.h"
#include "scumm/usage_bits.h"

void amigaAGATrace(const char *format, ...);

namespace Scumm {

enum {
	kStatFrames = 0,		// frames with actors
	kStatPlanned,			// of those, frames redrawn by strips
	kStatFull,				// full costume draws
	kStatPartial,			// actors redrawn in some strips only
	kStatPartialStrips,		// those strips
	kStatStrips,			// strips redone
	kStatDiffs,				// verify: frames that differ from the stock redraw
	kStatLastTime,
	kStatDropped,			// plans dropped for a change of draw order
	kStatSame,				// redraws asked by the engine that would have changed nothing
	kStatSkipped			// frames that were not drawn (frame skip), not counted in kStatFrames
};

static inline bool stripBit(const uint32 *strips, int i) {
	return (strips[i >> 5] >> (i & 31)) & 1;
}

// Everything a draw depends on, apart from the animation frame (the engine
// sets _needRedraw when that changes). Scale and clipping plane are worked
// out as drawActorCostume() would.
void Actor::amigaGetDrawState(AmigaDrawState &s) {
	s.x = _pos.x;
	s.y = _pos.y;
	s.elevation = _elevation;
	s.costume = _costume;
	s.facing = _facing;
	s.stopped = _cost.stopped;
	s.shadowMode = _shadowMode;

	if (_forceClip) {
		s.zbuf = _forceClip;
	} else if (isInClass(kObjectClassNeverClip)) {
		s.zbuf = 0;
	} else {
		s.zbuf = _vm->getMaskFromBox(_walkbox);
		if (s.zbuf > _vm->_gdi->_numZBuffer - 1)
			s.zbuf = _vm->_gdi->_numZBuffer - 1;
	}

	s.scaleX = _scalex;
	s.scaleY = _scaley;
	if (!_ignoreBoxes && !(_vm->_game.id == GID_SAMNMAX && (_vm->getBoxFlags(_walkbox) & kBoxIgnoreScale)))
		s.scaleX = s.scaleY = (byte)_vm->getScale(_walkbox, _pos.x, _pos.y);

	uint32 palette = 0;
	for (int i = 0; i < 32; i++)
		palette = palette * 31 + _palette[i];
	s.palette = palette;
}

// amiga_actor_redraw is read the first time somebody asks.
void ScummEngine::amigaInitActorRedraw() {
	ConfMan.registerDefault("amiga_actor_redraw", (int)kAmigaRedrawOn);
	_amigaRedrawMode = ConfMan.getInt("amiga_actor_redraw");
	if (_amigaRedrawMode < kAmigaRedrawOff || _amigaRedrawMode > kAmigaRedrawVerify)
		_amigaRedrawMode = kAmigaRedrawOn;
	if (_game.version != 6 || _game.heversion != 0 || (_game.features & GF_NEW_COSTUMES))
		_amigaRedrawMode = kAmigaRedrawOff;
#ifndef SCUMM_OPTIMISED_CODE
	// the strip clip is in base-costume-optimised.cpp only
	_amigaRedrawMode = kAmigaRedrawOff;
#endif
	amigaAGATrace("actor redraw: mode %d", _amigaRedrawMode);

	ConfMan.registerDefault("amiga_frame_skip", 1);
	_amigaSkipMax = CLIP<int>(ConfMan.getInt("amiga_frame_skip"), -3, 3);
	if (_game.version != 6 || _game.heversion != 0 || (_game.features & GF_NEW_COSTUMES))
		_amigaSkipMax = 0;
	amigaAGATrace("frame skip: %d", _amigaSkipMax);
}

/*
 * Frame skip (SCUMM v6, classic costumes).
 *
 * A SCUMM game counts its time in frames: a machine that needs twice the
 * time the game gives to a frame plays it at half speed, walks, animations
 * and script delays alike. When that happens some frames are not drawn. Such
 * a frame is a whole one for the game: input, scripts, walking, camera,
 * animations, sound, the object and background changes in the virtual
 * screen. What it leaves out is the redraw of the actors, the blast objects
 * and the copy to the screen, about half of the time of a frame on a 68020.
 * The next frame that is drawn finds every request where the engine left it
 * (_needRedraw, _needBgReset, the usage bits, the dirty rows of the virtual
 * screens) and does them all at once, the way the engine does when a script
 * asks for several things in one frame.
 *
 * Scripts can see _needRedraw (o6_wait waits for an animation with it), so
 * a frame that is not drawn leaves it as a drawn one would have: off, or on
 * for a costume cut by a side of the screen. The request is kept in
 * Actor::_amigaSkippedRedraw. What they see one frame late: the actor usage
 * bits, Actor::_top and _bottom and the actor pixels of the virtual screen
 * (o6_getActorFromXY, o6_getPixel) are those of the picture on the screen.
 *
 * Frames that are always drawn: a full redraw, a screen effect, the screen
 * faded out, the camera on the move, no room. Whatever copies the virtual
 * screen outside the frame (a banner, the menu, a fade asked by a script)
 * has the frame drawn first, see amigaFlushSkippedFrame().
 *
 * amiga_frame_skip in scummvm.ini: how many frames in a row may go undrawn
 * (0 to 3, default 1). A negative number skips that many frames after every
 * drawn one, whatever the speed of the machine (for tests).
 */

// Main loop, before the wait for the frame that starts.
void ScummEngine::amigaFrameSkipTick(int delta) {
	_amigaSkipWanted = false;
	_amigaSkipCarry = 0;
	if (_amigaRedrawMode < 0)
		amigaInitActorRedraw();
	const int maxRun = _amigaSkipMax;
	if (!maxRun)
		return;
	if (maxRun < 0) {
		_amigaSkipWanted = _amigaSkipRun < -maxRun;
		return;
	}

	if (delta != _amigaSkipDelta) {
		_amigaSkipDelta = delta;
		// (rounded up: a frame that takes its time to the ms owes nothing)
		_amigaSkipNominal = (int32)ceil(delta * 4 * (1000 / getTimerFrequency()));
	}
	const int32 nominal = _amigaSkipNominal;

	// waitForTimer() starts a frame the given time after the one before, or
	// at once when that time is over, and then what is over is lost: the
	// game runs slow. Here it is counted as owed, two frames at most. Frames
	// go undrawn while more than half a frame is owed, and a frame that ends
	// early gives back what it can by a shorter wait. Seconds over are a
	// pause, a dialog or the disk.
	const int32 late = (int32)(_system->getMillis() - _lastWaitTime) - nominal;
	if (late > 2000)
		_amigaSkipDebt = 0;
	else if (late > 0)
		_amigaSkipDebt = MIN<int32>(_amigaSkipDebt + late, 2 * nominal);
	_amigaSkipWanted = _amigaSkipDebt > nominal / 2 && _amigaSkipRun < maxRun;
	if (late < 0) {
		_amigaSkipCarry = MIN<int32>(_amigaSkipDebt, -late);
		_amigaSkipDebt -= _amigaSkipCarry;
	}

	// Drawn, undrawn, drawn, undrawn: an animation that goes back and forth
	// between two pictures would show one of them only. Every eighth run of
	// undrawn frames starts a frame later.
	if (_amigaSkipWanted && !_amigaSkipRun && ++_amigaSkipCycle >= 8) {
		_amigaSkipCycle = 0;
		_amigaSkipWanted = false;
	}
}

bool ScummEngine::amigaFrameSkipAllowed() const {
	return !_fullRedraw && !_doEffect && _screenEffectFlag && camera._cur.x == camera._last.x;
}

// In place of setActorRedrawFlags(), resetActorBgs() and the draws of
// processActors().
void ScummEngine::amigaSkipActors() {
	_amigaSkipRun++;
	_amigaRedrawStats[kStatSkipped]++;

	for (int j = 1; j < _numActors; j++) {
		Actor *a = _actors[j];
		if (a->_needRedraw && a->_costume && a->isInCurrentRoom()) {
			a->_amigaSkippedRedraw = true;
			// what drawActorCostume() leaves behind
			a->_needRedraw = a->_amigaPartlyHidden;
			a->amigaSetupScale();
		}
	}

	// resetActorBgs() takes "object drawn" off the strips, and redrawBGAreas()
	// draws the background again where it finds it. The strips still have to
	// be seen as changed: "background restored" says that to everybody else.
	for (int i = 0; i < _gdi->_numStrips; i++) {
		uint32 &top = gfxUsageBits[3 * (_screenStartStrip + i) + 2];
		if (top & 0x80000000)
			top = (top & 0x7FFFFFFF) | 0x40000000;
	}
}

// A frame that is drawn, before setActorRedrawFlags().
void ScummEngine::amigaUnskipActors() {
	if (!_amigaSkipRun)
		return;
	_amigaSkipRun = 0;

	for (int j = 1; j < _numActors; j++) {
		Actor *a = _actors[j];
		if (a->_amigaSkippedRedraw) {
			a->_amigaSkippedRedraw = false;
			// (hidden or gone since: _needBgReset takes it away)
			if (a->_visible && a->isInCurrentRoom())
				a->_needRedraw = true;
		}
	}
}

// Something is about to copy the virtual screen, or to wipe it, outside
// the frame: the actors of the frame that was not drawn are drawn now. Their
// animations have been stepped already.
bool ScummEngine::amigaFlushSkippedFrame() {
	// (a full redraw is on its way: after a load, or with the screen faded out)
	if (!_amigaSkipRun || _amigaSkipFrame || _currentRoom == 0 || _fullRedraw || _completeScreenRedraw || !_screenEffectFlag)
		return false;

	_amigaNoAnimate = true;
	scummLoop_handleActors();
	_amigaNoAnimate = false;
	return true;
}

// A new number for every shadow table that is seen, and which entries are
// not what they were.
void ScummEngine::amigaSyncShadowTable() {
	if (!_shadowPalette || _shadowPaletteSize != sizeof(_amigaShadowCopy))
		return;
	// (four entries at a time: this runs for every actor with shadow pixels)
	int same = 0;
	while (same < (int)sizeof(_amigaShadowCopy) && READ_UINT32(_amigaShadowCopy + same) == READ_UINT32(_shadowPalette + same))
		same += 4;
	if (same == (int)sizeof(_amigaShadowCopy))
		return;

	_amigaShadowGen++;
	uint32 *diff = _amigaShadowDiff[_amigaShadowGen & 7];
	memset(diff, 0, sizeof(_amigaShadowDiff[0]));
	for (int i = 0; i < 256; i++) {
		if (_amigaShadowCopy[i] != _shadowPalette[i])
			diff[i >> 5] |= (uint32)1 << (i & 31);
	}
	memcpy(_amigaShadowCopy, _shadowPalette, sizeof(_amigaShadowCopy));
}

// Which colours do the runs of a cel use, one bit each? Costume data does
// not change, so every cel is looked at once (as long as it stays in the
// table).
uint32 ScummEngine::amigaCelColors(int costume, uint32 offset, const byte *src, int pixels, int shr, int mask) {
	AmigaCelColors &e = _amigaCelColors[(costume * 131 + offset * 7 + (offset >> 8)) & 255];
	if (e.costume == costume && e.offset == offset)
		return e.used;

	uint32 used = 0;
	while (pixels > 0) {
		int len = *src++;
		used |= (uint32)1 << (len >> shr);
		len &= mask;
		if (!len)
			len = *src++;
		if (!len)
			break;	// malformed data
		pixels -= len;
	}
	e.costume = (uint16)costume;
	e.offset = offset;
	e.used = used;
	return used;
}

// markAsDirty() of the classic costumes, for every limb that is drawn with a
// shadow table. Pixels of palette entry 13 are drawn as shadowTable[what is
// there]: if the limb has any, note the colours in its rectangle.
void BaseCostumeRenderer::amigaNoteLimb(const Common::Rect &rect, int costume, uint32 offset, int numColors, int shr, int mask) {
	if (_vm->amigaActorRedrawMode() == ScummEngine::kAmigaRedrawOff)
		return;

	// with _shadowMode 0x20 every colour is drawn that way
	if (!(_shadowMode & 0x20)) {
		uint32 shadow = 0, used = 0xffffffff;
		bool more = false;
		for (int i = 0; i < numColors; i++) {
			if (_palette[i] == 13) {
				if (i < 32)
					shadow |= (uint32)1 << i;
				else
					more = true;
			}
		}
		if (!more) {
			if (!shadow)
				return;
			used = _vm->amigaCelColors(costume, offset, _srcPtr, _width * _height, shr, mask);
			if (!(used & shadow))
				return;
		}
		// A limb scaled down can draw a column over the one before: there the
		// shadow pixels go over the limb's own colours.
		if (_scaleX != 255) {
			for (int i = 0; i < numColors; i++) {
				if (i >= 32 || ((used >> i) & 1))
					_amigaShadowUnder[(_palette[i] & 255) >> 5] |= (uint32)1 << (_palette[i] & 31);
			}
		}
	}
	_amigaShadowLimb = true;

	const int left = MAX<int>(rect.left, _amigaClipRight ? _amigaClipLeft : 0);
	const int right = MIN<int>(rect.right, (_amigaClipRight ? _amigaClipRight : _out.w) - 1);
	const int top = MAX<int>(rect.top, 0);
	const int bottom = MIN<int>(rect.bottom, _out.h - 1);
	if (left > right || top > bottom)
		return;

	byte seen[256];
	memset(seen, 0, sizeof(seen));
	for (int y = top; y <= bottom; y++) {
		const byte *p = (const byte *)_out.getBasePtr(left, y);
		for (int n = right - left + 1; n > 0; n--)
			seen[*p++] = 1;
	}
	for (int i = 0; i < 256; i++) {
		if (seen[i])
			_amigaShadowUnder[i >> 5] |= (uint32)1 << (i & 31);
	}
}

// markAsDirty() of the classic costumes, for every limb of a full draw or of
// a dry run: everything the pixels of the limb come from goes into
// _amigaSignature. That is the cel, where it goes and how (the values
// paintCelByleRLECommon() has just worked out), the palette, the shadow mode
// and the clipping plane. Not in it: what is on the screen, the z-buffer and
// the contents of the shadow table, which the redraw plan follows by itself.
void BaseCostumeRenderer::amigaSignLimb(const Common::Rect &rect, const ByleRLEData &compData, int costume, uint32 offset, int numColors) {
	if (_vm->amigaActorRedrawMode() == ScummEngine::kAmigaRedrawOff)
		return;

	uint32 s0 = _amigaSignature[0], s1 = _amigaSignature[1];
#define SIGN(v) do { const uint32 value = (uint32)(v); s0 = s0 * 31 + value; s1 = s1 * 65599 + value; } while (0)
	if (!_amigaPaletteSigned) {
		uint32 p0 = 0, p1 = 0;
		for (int i = 0; i < numColors; i++) {
			p0 = p0 * 31 + _palette[i];
			p1 = p1 * 65599 + _palette[i];
		}
		_amigaPaletteSignature[0] = p0;
		_amigaPaletteSignature[1] = p1;
		_amigaPaletteSigned = true;
		// once per draw: one costume, one palette
		SIGN(p0);
		SIGN(p1);
		SIGN(numColors);
		SIGN(_shadowMode);
		SIGN(_shadowTable != nullptr);
		SIGN(_zbuf);
	}
	SIGN(costume);
	SIGN(offset);
	SIGN(_width);
	SIGN(_height);
	SIGN((_scaleX << 8) | _scaleY);
	SIGN(_drawActorToRight);
	SIGN(rect.left);
	SIGN(rect.top);
	SIGN(rect.right);
	SIGN(rect.bottom);
	SIGN(compData.x);
	SIGN(compData.y);
	SIGN(compData.scaleXIndex);
	SIGN(compData.scaleYIndex);
	// (the scale index of a limb cut by a side has the skipped columns in it)
	SIGN(_amigaLinesToSkip);
	SIGN(_amigaTrailingLinesToSkip);
	SIGN(compData.boundsRect.left);
	SIGN(compData.boundsRect.top);
	SIGN(compData.boundsRect.right);
	SIGN(compData.boundsRect.bottom);
#undef SIGN
	_amigaSignature[0] = s0;
	_amigaSignature[1] = s1;
}

// Did the shadow table change, since it was last looked at for this actor,
// for one of the colours in _amigaShadowSet?
bool Actor::amigaShadowChanged() {
	const uint32 gen = _vm->_amigaShadowGen;

	if (gen - _amigaShadowGen > ARRAYSIZE(_vm->_amigaShadowDiff))
		return true;
	for (uint32 g = _amigaShadowGen; g != gen;) {
		const uint32 *diff = _vm->_amigaShadowDiff[++g & 7];
		for (int k = 0; k < 8; k++) {
			if (_amigaShadowSet[k] & diff[k])
				return true;
		}
	}
	_amigaShadowGen = gen;
	return false;
}

// Take the shadow notes of the renderer after a draw: all new after a full
// one, added to what there is after a clipped one.
void Actor::amigaNoteShadow(BaseCostumeRenderer *bcr, bool add) {
	if (!add) {
		_amigaShadow = false;
		memset(_amigaShadowSet, 0, sizeof(_amigaShadowSet));
	}
	if (!bcr->_amigaShadowLimb || !_vm->_shadowPalette)
		return;

	// (a frame without a plan has not looked at the table yet)
	_vm->amigaSyncShadowTable();
	// The colours of a clipped draw come on top of the ones that are still
	// to be checked against the changes since _amigaShadowGen.
	if (!_amigaShadow)
		_amigaShadowGen = _vm->_amigaShadowGen;
	_amigaShadow = true;
	for (int i = 0; i < 8; i++)
		_amigaShadowSet[i] |= bcr->_amigaShadowUnder[i];

	// A scaled limb can draw a column over the last one, so a pixel can go
	// through the table more than once: the colours the table gives count
	// as well.
	// From every colour of the set, follow the table until it gives one that
	// is in the set (the colours added on the way are done by then).
	const byte *table = _vm->_shadowPalette;
	for (int k = 0; k < 8; k++) {
		for (uint32 w = _amigaShadowSet[k]; w; w &= w - 1) {
			int t = table[k * 32 + __builtin_ctz(w)];
			while (!stripBit(_amigaShadowSet, t)) {
				_amigaShadowSet[t >> 5] |= (uint32)1 << (t & 31);
				t = table[t];
			}
		}
	}
}

// drawActorCostume(), after a full draw.
void Actor::amigaNoteFullDraw(BaseCostumeRenderer *bcr) {
	const int xstart = _vm->_virtscr[kMainVirtScreen].xstart;

	amigaGetDrawState(_amigaDrawn);
	if (bcr->_amigaHullLeft <= bcr->_amigaHullRight) {
		_amigaHullLeft = (int16)(bcr->_amigaHullLeft + xstart);
		_amigaHullRight = (int16)(bcr->_amigaHullRight + xstart);
	} else {
		_amigaHullLeft = 0;
		_amigaHullRight = -1;
	}
	_amigaDrawnXstart = (int16)xstart;
	_amigaSeenFrame = _vm->_amigaFrame;
	_amigaSignature[0] = bcr->_amigaSignature[0];
	_amigaSignature[1] = bcr->_amigaSignature[1];
	_amigaWholeOnly = bcr->_amigaWholeOnly;
	// drawActorCostume() has just set _needRedraw to that
	_amigaPartlyHidden = _needRedraw;
	_amigaOwedRedraw = false;

	amigaNoteShadow(bcr, false);
	bcr->amigaResetNotes();

	_vm->_amigaRedrawStats[kStatFull]++;
}

// markRectAsDirty() for a limb drawn in the screen strips firstStrip to
// lastStrip only: what the stock call does (its rounding of columns left of
// the screen included), in those strips.
void ScummEngine::amigaMarkRectAsDirty(int left, int right, int top, int bottom, int dirtybit, int firstStrip, int lastStrip) {
	VirtScreen *vs = &_virtscr[kMainVirtScreen];
	int lp, rp;

	if (left > right || top > bottom)
		return;
	if (top > vs->h || bottom < 0)
		return;

	if (top < 0)
		top = 0;
	if (bottom > vs->h)
		bottom = vs->h;

	lp = left / 8 + _screenStartStrip;
	if (lp < 0)
		lp = 0;
	rp = (right + vs->xstart) / 8;
	if (rp >= 200)
		rp = 200;
	if (lp < _screenStartStrip + firstStrip)
		lp = _screenStartStrip + firstStrip;
	if (rp > _screenStartStrip + lastStrip)
		rp = _screenStartStrip + lastStrip;
	for (; lp <= rp; lp++)
		setGfxUsageBit(lp, dirtybit);

	lp = left / 8;
	rp = right / 8;
	if ((lp >= _gdi->_numStrips) || (rp < 0))
		return;
	if (lp < firstStrip)
		lp = firstStrip;
	if (rp > lastStrip)
		rp = lastStrip;

	while (lp <= rp) {
		if (top < vs->tdirty[lp])
			vs->tdirty[lp] = top;
		if (bottom > vs->bdirty[lp])
			vs->bdirty[lp] = bottom;
		lp++;
	}
}

// Where would the costume be drawn now? Columns as for markRectAsDirty(),
// false if nowhere. signature: what BaseCostumeRenderer::_amigaSignature
// would be after that draw.
bool Actor::amigaDryRun(int &left, int &right, uint32 *signature) {
	BaseCostumeRenderer *bcr = _vm->_costumeRenderer;
	const uint16 boxscale = _boxscale;
	const byte scalex = _scalex, scaley = _scaley;

	setupActorScale();
	prepareDrawActorCostume(bcr);
	bcr->_amigaDryRun = true;
	bcr->amigaResetNotes();
	bcr->drawCostume(_vm->_virtscr[kMainVirtScreen], _vm->_gdi->_numStrips, this, _drawToBackBuf);
	bcr->_amigaDryRun = false;

	// the real draw sets them again
	_boxscale = boxscale;
	_scalex = scalex;
	_scaley = scaley;

	left = bcr->_amigaHullLeft;
	right = bcr->_amigaHullRight;
	if (signature) {
		signature[0] = bcr->_amigaSignature[0];
		signature[1] = bcr->_amigaSignature[1];
	}
	bcr->amigaResetNotes();
	return left <= right;
}

// The actor did not change: draw it again in the strips of _amigaPartStrips
// only. The background is already back there (resetActorBgs()).
void Actor::amigaDrawPartial() {
	BaseCostumeRenderer *bcr = _vm->_costumeRenderer;
	const int numStrips = _vm->_gdi->_numStrips;

	setupActorScale();

	int i = 0;
	while (i < numStrips) {
		if (!stripBit(_amigaPartStrips, i)) {
			i++;
			continue;
		}
		const int first = i;
		while (i < numStrips && stripBit(_amigaPartStrips, i))
			i++;

		prepareDrawActorCostume(bcr);
		bcr->_amigaClipLeft = first * 8;
		bcr->_amigaClipRight = i * 8;
		bcr->drawCostume(_vm->_virtscr[kMainVirtScreen], numStrips, this, false);
		_vm->_amigaRedrawStats[kStatPartialStrips] += i - first;
	}
	bcr->_amigaClipLeft = bcr->_amigaClipRight = 0;
	amigaNoteShadow(bcr, true);
	bcr->amigaResetNotes();

	_amigaPartStrips[0] = _amigaPartStrips[1] = 0;
	_vm->_amigaRedrawStats[kStatPartial]++;
}

// Called from setActorRedrawFlags() in place of the stock "shares a strip"
// loop. False: no plan for this frame, the stock loop runs.
bool ScummEngine::amigaPlanActorRedraw() {
	_amigaRedrawPlan = false;

	if (amigaActorRedrawMode() == kAmigaRedrawOff)
		return false;

	// (amigaFinishActorRedraw() has done this, if processActors() got there)
	for (int j = 1; j < _numActors; j++) {
		Actor *a = _actors[j];
		if (a->_amigaOwedRedraw) {
			a->_amigaOwedRedraw = false;
			a->_needRedraw = true;
		}
	}

	const VirtScreen &vs = _virtscr[kMainVirtScreen];
	const int numStrips = _gdi->_numStrips;
	if (numStrips > 64 || (vs.xstart & 7) || !isLightOn())
		return false;

	// After a fade out the screen is black and the stock code paints the
	// actors back on it: leave that alone until the next fade in.
	if (!_screenEffectFlag)
		return false;

	// The shadow table is part of the draw of the actors with shadow pixels,
	// and colour cycling changes it all the time.
	if (_shadowPalette && _shadowPaletteSize != sizeof(_amigaShadowCopy))
		return false;
	amigaSyncShadowTable();

	// 1. What the stock code would redraw: every actor with something else in
	//    one of its strips, be it an actor or the "object drawn" and
	//    "background restored" bits.
	for (int j = 1; j < _numActors; j++) {
		Actor *a = _actors[j];
		a->_amigaStockRedraw = false;
		a->_amigaPartStrips[0] = a->_amigaPartStrips[1] = 0;
	}
	for (int i = 0; i < numStrips; i++) {
		const int strip = _screenStartStrip + i;
		const uint32 *usage = &gfxUsageBits[3 * strip];
		// one bit in all (an actor alone in the strip), or none: nothing
		uint32 bits = usage[0];
		if (!bits)
			bits = usage[1];
		else if (usage[1])
			bits = 3;
		if (!bits)
			bits = usage[2];
		else if (usage[2])
			bits = 3;
		if (!(bits & (bits - 1)))
			continue;
		for (int j = amigaNextActorInStrip(strip, 0); j; j = amigaNextActorInStrip(strip, j))
			_actors[j]->_amigaStockRedraw = true;
	}

	// 2. Of those, the ones that would not come out the same get a full
	//    redraw like before. The others keep _needRedraw off. An actor is
	//    only followed from one frame to the next: the first frame the stock
	//    code redraws it, it is drawn in full here too, whatever happened to
	//    it or over it while it was left alone.
	//    The engine also asks for a redraw when nothing can be seen of it:
	//    an animation that steps to the same picture, and every frame for a
	//    costume cut by a side of the screen (drawActorCostume()). There a
	//    dry run tells whether the limbs would be the same ones in the same
	//    places; if so the actor is an unchanged one, and one the stock code
	//    redraws.
	for (int j = 1; j < _numActors; j++) {
		Actor *a = _actors[j];
		if (a->_amigaStockRedraw || a->_needRedraw) {
			const bool asked = a->_needRedraw;
			// (an unchanged actor is drawn from the limbs of its last full
			// draw: if one of them cannot be drawn in strips, the stock way)
			bool same = a->_costume && a->isInCurrentRoom() && !a->_drawToBackBuf && a->_top != 0x7fffffff &&
				a->_amigaSeenFrame + 1 == _amigaFrame && !a->_amigaWholeOnly;
			// A new shadow table: did it change for the colours under the
			// shadow pixels of this actor?
			if (same && a->_amigaShadow && a->_amigaShadowGen != _amigaShadowGen)
				same = !a->amigaShadowChanged();
			if (same) {
				Actor::AmigaDrawState now;
				a->amigaGetDrawState(now);
				same = now == a->_amigaDrawn;
			}
			// The camera moved since: a limb cut by the side of the screen, or
			// out of it, is another draw (and keeps _needRedraw on).
			if (same && a->_amigaDrawnXstart != vs.xstart) {
				const int left = MAX<int>(a->_amigaDrawnXstart, vs.xstart);
				const int right = MIN<int>(a->_amigaDrawnXstart, vs.xstart) + numStrips * 8;
				// (a limb scaled down to one column is not drawn in column 0)
				same = a->_amigaHullLeft <= a->_amigaHullRight && a->_amigaHullLeft > left && a->_amigaHullRight < right;
			}
			// (with _needBgReset the background comes back under it first)
			if (same && asked && a->_needBgReset)
				same = false;
			if (same && asked) {
				int left, right;
				uint32 signature[2];
				a->amigaDryRun(left, right, signature);
				a->_amigaDryFrame = _amigaFrame;
				a->_amigaDryLeft = (int16)CLIP<int>(left, -0x8000, 0x7fff);
				a->_amigaDryRight = (int16)CLIP<int>(right, -0x8000, 0x7fff);
				same = signature[0] == a->_amigaSignature[0] && signature[1] == a->_amigaSignature[1];
			}
			if (same) {
				a->_amigaSeenFrame = _amigaFrame;
				// the stock redraw would leave these behind
				a->amigaSetupScale();
				if (asked) {
					// the stock code draws it, and asks again if it is cut:
					// amigaFinishActorRedraw() does that part
					a->_needRedraw = false;
					a->_amigaOwedRedraw = a->_amigaPartlyHidden;
					a->_amigaStockRedraw = true;
					_amigaRedrawStats[kStatSame]++;
				}
			} else {
				a->_needRedraw = true;
			}
		}
		if (a->_needRedraw)
			a->_amigaStockRedraw = true;
	}

	// 3. Strips to redo: object and background changes, where the actors to
	//    redraw (or to remove) are, where they will be.
	memset(_amigaRedrawStrip, 0, sizeof(_amigaRedrawStrip));
	const int scrolled = camera._cur.x / 8 - camera._last.x / 8;
	for (int i = 0; i < numStrips; i++) {
		const int strip = _screenStartStrip + i;
		const uint32 *usage = &gfxUsageBits[3 * strip];
		// "object drawn" and "background restored", the two top bits
		if (usage[2] & 0xC0000000) {
			_amigaRedrawStrip[i] = 1;
			continue;
		}
		// no actor
		if (!(usage[0] | usage[1] | (usage[2] & 0x3FFFFFFF)))
			continue;
		// rows written since the last screen update with no usage bit set
		// (text, boxes): the stock redraw puts the actors back over them.
		// What was written before the camera moved is under the strip
		// number of that time.
		int writtenTop = vs.tdirty[i], writtenBottom = vs.bdirty[i];
		if (scrolled && i + scrolled >= 0 && i + scrolled < numStrips) {
			writtenTop = MIN<int>(writtenTop, vs.tdirty[i + scrolled]);
			writtenBottom = MAX<int>(writtenBottom, vs.bdirty[i + scrolled]);
		}
		const bool written = writtenBottom > writtenTop;
		for (int j = amigaNextActorInStrip(strip, 0); j; j = amigaNextActorInStrip(strip, j)) {
			const Actor *a = _actors[j];
			// the stock test of resetActorBgs()
			if ((a->_top != 0x7fffffff && a->_needRedraw) || a->_needBgReset) {
				_amigaRedrawStrip[i] = 1;
				break;
			}
			if (written && a->_amigaStockRedraw && a->_top <= writtenBottom && a->_bottom >= writtenTop) {
				_amigaRedrawStrip[i] = 1;
				break;
			}
		}
	}
	for (int j = 1; j < _numActors; j++) {
		Actor *a = _actors[j];
		int left, right;
		if (!a->_needRedraw || !a->_costume || !a->isInCurrentRoom())
			continue;
		// (step 2 may have done it already)
		bool drawn;
		if (a->_amigaDryFrame == _amigaFrame) {
			left = a->_amigaDryLeft;
			right = a->_amigaDryRight;
			drawn = left <= right;
		} else {
			drawn = a->amigaDryRun(left, right);
		}
		if (drawn) {
			// markRectAsDirty() arithmetic, screen strips
			int first = left / 8, last = right / 8;
			if (first < 0)
				first = 0;
			if (last >= numStrips)
				last = numStrips - 1;
			for (int i = first; i <= last; i++)
				_amigaRedrawStrip[i] = 1;
		}
	}

	// 4. The unchanged actors in those strips are redrawn there only.
	for (int i = 0; i < numStrips; i++) {
		if (!_amigaRedrawStrip[i])
			continue;
		_amigaRedrawStats[kStatStrips]++;
		const int strip = _screenStartStrip + i;
		for (int j = amigaNextActorInStrip(strip, 0); j; j = amigaNextActorInStrip(strip, j)) {
			Actor *a = _actors[j];
			if (a->_amigaStockRedraw && !a->_needRedraw && !a->_needBgReset)
				a->_amigaPartStrips[i >> 5] |= (uint32)1 << (i & 31);
		}
	}

	_amigaRedrawPlan = true;
	return true;
}

// The frame becomes a stock one after all. resetActorBgs() has already run:
// do for the unchanged actors what it does for the ones to redraw.
void ScummEngine::amigaDropActorRedrawPlan() {
	const int numStrips = _gdi->_numStrips;

	for (int j = 1; j < _numActors; j++) {
		Actor *a = _actors[j];
		if (!a->_amigaStockRedraw || a->_needRedraw)
			continue;
		for (int i = 0; i < numStrips; i++) {
			const int strip = _screenStartStrip + i;
			if (testGfxUsageBit(strip, j)) {
				clearGfxUsageBit(strip, j);
				if ((a->_bottom - a->_top) >= 0)
					_gdi->resetBackground(a->_top, a->_bottom, i);
			}
		}
		a->_amigaPartStrips[0] = a->_amigaPartStrips[1] = 0;
		a->_needRedraw = true;
		a->_amigaOwedRedraw = false;
	}
	_amigaRedrawPlan = false;
}

// processActors(), list sorted. Two unchanged actors that swapped places in
// the draw order (new layer, or the sort that is not stable) overlap the
// other way round from now on: only a stock frame gets that right.
void ScummEngine::amigaCheckActorOrder(int numActors) {
	bool swapped = false;

	_amigaNumSorted = numActors;
	if (_amigaRedrawPlan) {
		for (int k = 0; k < numActors && !swapped; k++) {
			const Actor *a = _sortedActors[k];
			if (!a->_amigaStockRedraw || a->_needRedraw || a->_amigaRank == 0xff)
				continue;
			for (int l = k + 1; l < numActors; l++) {
				const Actor *b = _sortedActors[l];
				if (b->_amigaStockRedraw && !b->_needRedraw && b->_amigaRank < a->_amigaRank) {
					swapped = true;
					break;
				}
			}
		}
	}

	for (int j = 1; j < _numActors; j++)
		_actors[j]->_amigaRank = 0xff;
	for (int k = 0; k < numActors; k++)
		_sortedActors[k]->_amigaRank = (byte)k;

	if (swapped) {
		_amigaRedrawStats[kStatDropped]++;
		amigaDropActorRedrawPlan();
	}
}

// End of processActors().
void ScummEngine::amigaFinishActorRedraw() {
	const int numStrips = _gdi->_numStrips;
	_amigaRedrawStats[kStatFrames]++;

	if (_amigaRedrawPlan) {
		_amigaRedrawStats[kStatPlanned]++;

		if (_amigaRedrawMode == kAmigaRedrawVerify) {
			// Stock redraw of everything the stock code would have redrawn, on
			// top of what is there: nothing may change. Actors that were alone
			// in their strips are not redrawn by the stock code even when
			// another one has just been drawn over them, so those strips keep
			// what they have.
			VirtScreen &vs = _virtscr[kMainVirtScreen];
			const int w = numStrips * 8, h = vs.h;
			static byte *before = nullptr;
			static int beforeSize = 0;
			if (beforeSize < w * h) {
				free(before);
				before = (byte *)malloc(w * h);
				beforeSize = before ? w * h : 0;
			}
			if (before) {
				byte aloneStrip[64];
				for (int y = 0; y < h; y++)
					memcpy(before + y * w, vs.getPixels(0, y), w);

				for (int i = 0; i < numStrips; i++) {
					const int strip = _screenStartStrip + i;
					bool alone = false;
					for (int j = 1; j < _numActors; j++) {
						if (testGfxUsageBit(strip, j) && !_actors[j]->_amigaStockRedraw)
							alone = true;
					}
					aloneStrip[i] = alone;
					if (alone)
						continue;
					for (int j = 1; j < _numActors; j++) {
						const Actor *a = _actors[j];
						if (testGfxUsageBit(strip, j) && a->_top != 0x7fffffff && a->_bottom - a->_top >= 0)
							_gdi->resetBackground(a->_top, a->_bottom, i);
					}
				}
				for (int k = 0; k < _amigaNumSorted; k++) {
					Actor *a = _sortedActors[k];
					if (a->_costume && a->_amigaStockRedraw && !a->_drawToBackBuf) {
						const bool needRedraw = a->_needRedraw;
						a->drawActorCostume(true);
						a->_needRedraw = needRedraw;
					}
				}
				_costumeRenderer->amigaResetNotes();

				// (the strips that were not restored are no reference: shadow
				// pixels have been through the table twice there)
				int diffs = 0, firstX = -1, firstY = -1;
				for (int y = 0; y < h; y++) {
					byte *now = (byte *)vs.getPixels(0, y);
					const byte *was = before + y * w;
					if (!memcmp(now, was, w))
						continue;
					for (int x = 0; x < w; x++) {
						if (now[x] != was[x] && !aloneStrip[x >> 3]) {
							if (!diffs) {
								firstX = x;
								firstY = y;
							}
							diffs++;
						}
					}
					// the check leaves the screen as it found it
					memcpy(now, was, w);
				}
				if (diffs) {
					_amigaRedrawStats[kStatDiffs]++;
					if (_amigaRedrawStats[kStatDiffs] <= 50)
						amigaAGATrace("actor redraw: frame %u differs from the stock redraw, %d pixels, first at %d,%d, room %d",
									  (unsigned)_amigaRedrawStats[kStatFrames], diffs, firstX, firstY, _currentRoom);
				}
			}

			// held back in processActors()
			for (int k = 0; k < _amigaNumSorted && !_amigaNoAnimate; k++) {
				if (_sortedActors[k]->_costume)
					_sortedActors[k]->animateCostume();
			}
		}
	}

	// What the stock draw of a costume cut by a side of the screen leaves
	// behind (amigaPlanActorRedraw(), step 2), before a script or a save can
	// look at it.
	for (int j = 1; j < _numActors; j++) {
		Actor *a = _actors[j];
		if (a->_amigaOwedRedraw) {
			a->_amigaOwedRedraw = false;
			a->_needRedraw = true;
		}
	}

	_amigaFrame++;

	if ((_amigaRedrawStats[kStatFrames] % 100) == 0) {
		const uint32 now = g_system->getMillis();
		amigaAGATrace("actor redraw: 100 frames in %u ms, %u skipped, %u by strips (%u strips), %u full draws, %u partial (%u strips), %u same, %u dropped, %u differ",
					  (unsigned)(now - _amigaRedrawStats[kStatLastTime]), (unsigned)_amigaRedrawStats[kStatSkipped],
					  (unsigned)_amigaRedrawStats[kStatPlanned],
					  (unsigned)_amigaRedrawStats[kStatStrips], (unsigned)_amigaRedrawStats[kStatFull],
					  (unsigned)_amigaRedrawStats[kStatPartial], (unsigned)_amigaRedrawStats[kStatPartialStrips],
					  (unsigned)_amigaRedrawStats[kStatSame],
					  (unsigned)_amigaRedrawStats[kStatDropped], (unsigned)_amigaRedrawStats[kStatDiffs]);
		_amigaRedrawStats[kStatLastTime] = now;
		_amigaRedrawStats[kStatPlanned] = _amigaRedrawStats[kStatStrips] = _amigaRedrawStats[kStatFull] = 0;
		_amigaRedrawStats[kStatPartial] = _amigaRedrawStats[kStatPartialStrips] = _amigaRedrawStats[kStatDropped] = 0;
		_amigaRedrawStats[kStatSame] = _amigaRedrawStats[kStatSkipped] = 0;
	}
}

} // End of namespace Scumm

#endif // AMIGAAGA
