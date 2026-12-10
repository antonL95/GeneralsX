#include "GameLogic/ShroudQueue.h"

#include <algorithm>

void ShroudQueue::reset()
{
	m_queued.clear();
	m_parkedHorde.clear();
	m_compactionLimit = SPARE;
	m_tracked = false;
}

void ShroudQueue::invalidated(std::uint32_t id, State &state)
{
	if (!m_tracked || state != State::None)
		return;
	state = State::Queued;
	m_queued.push_back(id);
}

void ShroudQueue::recomputed(State &state)
{
	state = State::None;
}

void ShroudQueue::park(std::uint32_t id, State &state, bool horde)
{
	if (!m_tracked)
		return;
	state = horde ? State::ParkedHorde : State::Parked;
	if (horde)
		m_parkedHorde.push_back(id);
}

void ShroudQueue::unpark(std::uint32_t id, State &state)
{
	if (!m_tracked || (state != State::Parked && state != State::ParkedHorde))
		return;
	state = State::Queued;
	m_queued.push_back(id);
}

void ShroudQueue::sortUnique(std::vector<std::uint32_t> &list)
{
	std::sort(list.begin(), list.end());
	list.erase(std::unique(list.begin(), list.end()), list.end());
}
