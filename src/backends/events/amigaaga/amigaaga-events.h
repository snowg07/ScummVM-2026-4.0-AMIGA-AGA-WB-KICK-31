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


#ifndef BACKENDS_EVENTS_AMIGAAGA_H
#define BACKENDS_EVENTS_AMIGAAGA_H

#include "common/events.h"
#include "common/queue.h"

class AmigaAGAGraphicsManager;

/**
 * Translates Intuition IDCMP messages (raw keys, mouse buttons, relative
 * mouse movement) of the backdrop window into ScummVM events. CTRL-C sent
 * to the process (e.g. from the Shell) quits ScummVM.
 */
class AmigaAGAEventSource : public Common::EventSource {
public:
	AmigaAGAEventSource();
	~AmigaAGAEventSource() override;

	void setGraphicsManager(AmigaAGAGraphicsManager *graphicsManager) { _graphicsManager = graphicsManager; }

	bool pollEvent(Common::Event &event) override;

private:
	void processMessages();
	void queueKey(uint16 code, uint16 qualifier, void *iaddress);
	void queueMouseButton(uint16 code);
	void queueMouseMove();

	AmigaAGAGraphicsManager *_graphicsManager = nullptr;
	Common::Queue<Common::Event> _events;
	int _pendingDx = 0;
	int _pendingDy = 0;
	bool _quitSent = false;
};

#endif
