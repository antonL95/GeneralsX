#pragma once

#include <cstdint>

class PathfindCycleGuard
{
public:
	explicit PathfindCycleGuard(uint32_t limit) : m_limit(limit), m_steps(0) {}

	bool step()
	{
		if (m_steps >= m_limit)
			return false;
		++m_steps;
		return true;
	}

private:
	uint32_t m_limit;
	uint32_t m_steps;
};
