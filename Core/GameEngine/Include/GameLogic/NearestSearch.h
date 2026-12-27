#pragma once

enum class NearestSearchReach
{
	FirstRingFound,
	WholeRange,
};

class NearestSearch
{
public:
	NearestSearch(int lastRing, NearestSearchReach reach) : m_lastRing(lastRing), m_reach(reach) {}

	const int& lastRing() const { return m_lastRing; }

	void found(int ring)
	{
		if (!m_found && m_reach == NearestSearchReach::FirstRingFound)
			m_lastRing = ring;
		m_found = true;
	}

private:
	int m_lastRing;
	NearestSearchReach m_reach;
	bool m_found = false;
};
