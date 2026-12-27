#pragma once

#include <algorithm>

enum class NearestSearchReach
{
	FirstRingFound,
	Nearest,
	WholeRange,
};

class FarthestBodyReach
{
public:
	void noteFilled(float reach) { m_filled = std::max(m_filled, reach); }
	void noteMoved(float reach) { m_moved = std::max(m_moved, reach); }
	void forgetMoves() { m_moved = 0.0f; }
	void reset() { m_filled = m_moved = 0.0f; }
	float get() const { return std::max(m_filled, m_moved); }

private:
	float m_filled = 0.0f;
	float m_moved = 0.0f;
};

class NearestSearch
{
public:
	NearestSearch(int lastRing, NearestSearchReach reach, float bothBodies, float cellSize) :
		m_lastRing(lastRing), m_reach(reach), m_bothBodies(bothBodies), m_cellSize(cellSize) {}

	const int& lastRing() const { return m_lastRing; }

	template<typename Distance>
	void found(int ring, Distance distance)
	{
		if (m_reach == NearestSearchReach::Nearest)
			m_lastRing = std::min(m_lastRing, lastRingOfNearer(distance()));
		else if (!m_found && m_reach == NearestSearchReach::FirstRingFound)
			m_lastRing = ring;
		m_found = true;
	}

private:
	int lastRingOfNearer(float distance) const
	{
		constexpr float roundingSlack = 0.5f;
		const float cells = (distance + m_bothBodies + roundingSlack) / m_cellSize;
		return cells < static_cast<float>(m_lastRing) ? static_cast<int>(cells) + 1 : m_lastRing;
	}

	int m_lastRing;
	NearestSearchReach m_reach;
	float m_bothBodies;
	float m_cellSize;
	bool m_found = false;
};
