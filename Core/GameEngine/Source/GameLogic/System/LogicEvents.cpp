#include "PreRTS.h"

#include "GameLogic/LogicEvents.h"

void LogicEventBuffer::appendSound(const AudioEventRTS& sound)
{
	m_events.push_back(LogicEvent{LogicEvent::Kind::Sound, sound});
}

void LogicEventBuffer::drain()
{
	if (m_draining)
		return;
	m_draining = TRUE;
	m_drained.swap(m_events);
	for (const LogicEvent& event : m_drained)
		LogicEventPlayer::play(event);
	m_drained.clear();
	m_draining = FALSE;
}
