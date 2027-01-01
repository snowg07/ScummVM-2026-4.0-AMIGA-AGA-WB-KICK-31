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

#include "backends/events/amigaaga/amigaaga-events.h"
#include "backends/graphics/amigaaga/amigaaga-graphics.h"
#include "backends/platform/amigaaga/osystem_amigaaga.h"
#include "common/keyboard.h"

// AmigaOS headers last: the NDK inline headers define function-like macros
#include <exec/ports.h>
#include <dos/dos.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/keymap.h>

// intuition.h defines these as macros, clashing with Common::KeyCode
#undef KEYCODE_LESS
#undef KEYCODE_GREATER

struct Library *KeymapBase = nullptr;

namespace {

// raw key (US positions) -> KeyCode
Common::KeyCode rawKeyToKeyCode(uint16 raw) {
	static const Common::KeyCode kLetters1[] = {	// 0x10..0x19
		Common::KEYCODE_q, Common::KEYCODE_w, Common::KEYCODE_e, Common::KEYCODE_r, Common::KEYCODE_t,
		Common::KEYCODE_y, Common::KEYCODE_u, Common::KEYCODE_i, Common::KEYCODE_o, Common::KEYCODE_p
	};
	static const Common::KeyCode kLetters2[] = {	// 0x20..0x28
		Common::KEYCODE_a, Common::KEYCODE_s, Common::KEYCODE_d, Common::KEYCODE_f, Common::KEYCODE_g,
		Common::KEYCODE_h, Common::KEYCODE_j, Common::KEYCODE_k, Common::KEYCODE_l
	};
	static const Common::KeyCode kLetters3[] = {	// 0x31..0x37
		Common::KEYCODE_z, Common::KEYCODE_x, Common::KEYCODE_c, Common::KEYCODE_v, Common::KEYCODE_b,
		Common::KEYCODE_n, Common::KEYCODE_m
	};

	if (raw >= 0x01 && raw <= 0x09)
		return (Common::KeyCode)(Common::KEYCODE_1 + raw - 0x01);
	if (raw >= 0x10 && raw <= 0x19)
		return kLetters1[raw - 0x10];
	if (raw >= 0x20 && raw <= 0x28)
		return kLetters2[raw - 0x20];
	if (raw >= 0x31 && raw <= 0x37)
		return kLetters3[raw - 0x31];
	if (raw >= 0x50 && raw <= 0x59)
		return (Common::KeyCode)(Common::KEYCODE_F1 + raw - 0x50);

	switch (raw) {
	case 0x00: return Common::KEYCODE_BACKQUOTE;
	case 0x0A: return Common::KEYCODE_0;
	case 0x0B: return Common::KEYCODE_MINUS;
	case 0x0C: return Common::KEYCODE_EQUALS;
	case 0x0D: return Common::KEYCODE_BACKSLASH;
	case 0x0F: return Common::KEYCODE_KP0;
	case 0x1A: return Common::KEYCODE_LEFTBRACKET;
	case 0x1B: return Common::KEYCODE_RIGHTBRACKET;
	case 0x1D: return Common::KEYCODE_KP1;
	case 0x1E: return Common::KEYCODE_KP2;
	case 0x1F: return Common::KEYCODE_KP3;
	case 0x29: return Common::KEYCODE_SEMICOLON;
	case 0x2A: return Common::KEYCODE_QUOTE;
	case 0x2B: return Common::KEYCODE_HASH;
	case 0x2D: return Common::KEYCODE_KP4;
	case 0x2E: return Common::KEYCODE_KP5;
	case 0x2F: return Common::KEYCODE_KP6;
	case 0x30: return Common::KEYCODE_LESS;
	case 0x38: return Common::KEYCODE_COMMA;
	case 0x39: return Common::KEYCODE_PERIOD;
	case 0x3A: return Common::KEYCODE_SLASH;
	case 0x3C: return Common::KEYCODE_KP_PERIOD;
	case 0x3D: return Common::KEYCODE_KP7;
	case 0x3E: return Common::KEYCODE_KP8;
	case 0x3F: return Common::KEYCODE_KP9;
	case 0x40: return Common::KEYCODE_SPACE;
	case 0x41: return Common::KEYCODE_BACKSPACE;
	case 0x42: return Common::KEYCODE_TAB;
	case 0x43: return Common::KEYCODE_KP_ENTER;
	case 0x44: return Common::KEYCODE_RETURN;
	case 0x45: return Common::KEYCODE_ESCAPE;
	case 0x46: return Common::KEYCODE_DELETE;
	case 0x4A: return Common::KEYCODE_KP_MINUS;
	case 0x4C: return Common::KEYCODE_UP;
	case 0x4D: return Common::KEYCODE_DOWN;
	case 0x4E: return Common::KEYCODE_RIGHT;
	case 0x4F: return Common::KEYCODE_LEFT;
	case 0x5A: return Common::KEYCODE_LEFTPAREN;
	case 0x5B: return Common::KEYCODE_RIGHTPAREN;
	case 0x5C: return Common::KEYCODE_KP_DIVIDE;
	case 0x5D: return Common::KEYCODE_KP_MULTIPLY;
	case 0x5E: return Common::KEYCODE_KP_PLUS;
	case 0x5F: return Common::KEYCODE_HELP;
	case 0x60: return Common::KEYCODE_LSHIFT;
	case 0x61: return Common::KEYCODE_RSHIFT;
	case 0x62: return Common::KEYCODE_CAPSLOCK;
	case 0x63: return Common::KEYCODE_LCTRL;
	case 0x64: return Common::KEYCODE_LALT;
	case 0x65: return Common::KEYCODE_RALT;
	case 0x66: return Common::KEYCODE_LSUPER;
	case 0x67: return Common::KEYCODE_RSUPER;
	default:   return Common::KEYCODE_INVALID;
	}
}

byte qualifierToModifiers(uint16 qualifier) {
	byte flags = 0;
	if (qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))
		flags |= Common::KBD_SHIFT;
	if (qualifier & IEQUALIFIER_CONTROL)
		flags |= Common::KBD_CTRL;
	if (qualifier & (IEQUALIFIER_LALT | IEQUALIFIER_RALT))
		flags |= Common::KBD_ALT;
	if (qualifier & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND))
		flags |= Common::KBD_META;
	if (qualifier & IEQUALIFIER_CAPSLOCK)
		flags |= Common::KBD_CAPS;
	return flags;
}

} // End of anonymous namespace

AmigaAGAEventSource::AmigaAGAEventSource() {
	if (!KeymapBase)
		KeymapBase = OpenLibrary((CONST_STRPTR)"keymap.library", 37);
}

AmigaAGAEventSource::~AmigaAGAEventSource() {
	if (KeymapBase) {
		CloseLibrary(KeymapBase);
		KeymapBase = nullptr;
	}
}

bool AmigaAGAEventSource::pollEvent(Common::Event &event) {
	static uint32 s_calls = 0;
	if (++s_calls <= 3 || (s_calls % 500) == 0)
		amigaAGATrace("pollEvent #%u", (unsigned)s_calls);
	if (g_amigaAGASystem)
		g_amigaAGASystem->update();

	if (_events.empty())
		processMessages();

	if (_events.empty())
		return false;

	event = _events.pop();

	static uint32 s_logged = 0;
	if (event.type != Common::EVENT_MOUSEMOVE || (s_logged % 10) == 0) {
		if (s_logged < 60)
			amigaAGATrace("event type %d key %d ascii %d flags %d mouse %d,%d", (int)event.type,
						  (int)event.kbd.keycode, (int)event.kbd.ascii, (int)event.kbd.flags,
						  (int)event.mouse.x, (int)event.mouse.y);
	}
	s_logged++;
	return true;
}

void AmigaAGAEventSource::processMessages() {
	if (!_quitSent && (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C)) {
		Common::Event event;
		event.type = Common::EVENT_QUIT;
		_events.push(event);
		_quitSent = true;
		return;
	}

	if (!_graphicsManager || !_graphicsManager->getWindow())
		return;

	struct Window *window = (struct Window *)_graphicsManager->getWindow();
	struct IntuiMessage *msg;

	while ((msg = (struct IntuiMessage *)GetMsg(window->UserPort)) != nullptr) {
		const ULONG msgClass = msg->Class;
		const UWORD code = msg->Code;
		const UWORD qualifier = msg->Qualifier;
		const WORD mouseX = msg->MouseX;
		const WORD mouseY = msg->MouseY;
		// RAWKEY: IAddress -> previous codes, MapRawKey() needs them for dead keys
		APTR iaddress = (msgClass == IDCMP_RAWKEY && msg->IAddress) ? *(APTR *)msg->IAddress : nullptr;

		ReplyMsg((struct Message *)msg);

		switch (msgClass) {
		case IDCMP_MOUSEMOVE:
			// IDCMP_DELTAMOVE: relative movement, coalesced below
			_pendingDx += mouseX;
			_pendingDy += mouseY;
			break;
		case IDCMP_MOUSEBUTTONS:
			queueMouseMove();
			queueMouseButton(code);
			break;
		case IDCMP_RAWKEY:
			queueMouseMove();
			queueKey(code, qualifier, iaddress);
			break;
		default:
			break;
		}
	}

	queueMouseMove();
}

void AmigaAGAEventSource::queueMouseMove() {
	if (_pendingDx == 0 && _pendingDy == 0)
		return;

	_graphicsManager->moveMouse(_pendingDx, _pendingDy);
	_pendingDx = _pendingDy = 0;

	Common::Event event;
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse = _graphicsManager->getMousePosition();
	_events.push(event);
}

void AmigaAGAEventSource::queueMouseButton(uint16 code) {
	Common::Event event;
	event.mouse = _graphicsManager->getMousePosition();

	switch (code) {
	case SELECTDOWN: event.type = Common::EVENT_LBUTTONDOWN; break;
	case SELECTUP:   event.type = Common::EVENT_LBUTTONUP; break;
	case MENUDOWN:   event.type = Common::EVENT_RBUTTONDOWN; break;
	case MENUUP:     event.type = Common::EVENT_RBUTTONUP; break;
	case MIDDLEDOWN: event.type = Common::EVENT_MBUTTONDOWN; break;
	case MIDDLEUP:   event.type = Common::EVENT_MBUTTONUP; break;
	default: return;
	}

	_events.push(event);
}

void AmigaAGAEventSource::queueKey(uint16 code, uint16 qualifier, void *iaddress) {
	const bool keyUp = (code & IECODE_UP_PREFIX) != 0;
	const uint16 raw = code & ~IECODE_UP_PREFIX;

	// mouse wheel, the NewMouse standard (NM_WHEEL_UP/DOWN): what the wheel
	// drivers of USB stacks and mouse adapters send
	if (raw == 0x7A || raw == 0x7B) {
		if (!keyUp) {
			Common::Event wheel;
			wheel.type = (raw == 0x7A) ? Common::EVENT_WHEELUP : Common::EVENT_WHEELDOWN;
			wheel.mouse = _graphicsManager->getMousePosition();
			_events.push(wheel);
		}
		return;
	}

	if (raw >= 0x68)
		return;	// mouse buttons and special codes arrive as RAWKEY too

	Common::Event event;
	event.type = keyUp ? Common::EVENT_KEYUP : Common::EVENT_KEYDOWN;
	event.kbdRepeat = (qualifier & IEQUALIFIER_REPEAT) != 0;
	event.kbd.keycode = rawKeyToKeyCode(raw);
	event.kbd.flags = qualifierToModifiers(qualifier);
	event.kbd.ascii = 0;

	// ascii comes from the user's keymap
	if (KeymapBase) {
		struct InputEvent ie;
		memset(&ie, 0, sizeof(ie));
		ie.ie_Class = IECLASS_RAWKEY;
		ie.ie_Code = raw;
		ie.ie_Qualifier = qualifier;
		ie.ie_EventAddress = iaddress;

		char buffer[8];
		const LONG len = MapRawKey(&ie, (STRPTR)buffer, sizeof(buffer), nullptr);
		if (len == 1) {
			const byte c = (byte)buffer[0];
			if (c >= 32 && c != 127)
				event.kbd.ascii = c;
			// letters too, for AZERTY/QWERTZ
			if (c >= 'a' && c <= 'z')
				event.kbd.keycode = (Common::KeyCode)(Common::KEYCODE_a + c - 'a');
			else if (c >= 'A' && c <= 'Z')
				event.kbd.keycode = (Common::KeyCode)(Common::KEYCODE_a + c - 'A');
		}
	}

	if (event.kbd.ascii == 0) {
		switch (event.kbd.keycode) {
		case Common::KEYCODE_RETURN:
		case Common::KEYCODE_KP_ENTER:  event.kbd.ascii = Common::ASCII_RETURN; break;
		case Common::KEYCODE_ESCAPE:    event.kbd.ascii = Common::ASCII_ESCAPE; break;
		case Common::KEYCODE_BACKSPACE: event.kbd.ascii = Common::ASCII_BACKSPACE; break;
		case Common::KEYCODE_TAB:       event.kbd.ascii = Common::ASCII_TAB; break;
		case Common::KEYCODE_SPACE:     event.kbd.ascii = Common::ASCII_SPACE; break;
		default:
			if (event.kbd.keycode >= Common::KEYCODE_F1 && event.kbd.keycode <= Common::KEYCODE_F10)
				event.kbd.ascii = Common::ASCII_F1 + (event.kbd.keycode - Common::KEYCODE_F1);
			break;
		}
	}

	if (event.kbd.keycode == Common::KEYCODE_INVALID && event.kbd.ascii == 0)
		return;

	_events.push(event);
}
