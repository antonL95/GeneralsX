#pragma once

#include <vector>

#include "Common/AudioEventRTS.h"

struct LogicEvent
{
	enum class Kind
	{
		Sound
	};

	Kind kind;
	AudioEventRTS sound;
};

class LogicEventBuffer
{
public:
	void appendSound(const AudioEventRTS& sound);
	void clear() { m_events.clear(); }
	Bool empty() const { return m_events.empty(); }
	Bool isDraining() const { return m_draining; }
	void drain();

private:
	std::vector<LogicEvent> m_events;
	std::vector<LogicEvent> m_drained;
	Bool m_draining = FALSE;
};

namespace LogicEventPlayer
{
void play(const LogicEvent& event);
}
