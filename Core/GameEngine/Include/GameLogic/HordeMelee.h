#pragma once

#include "GameLogic/CellReach.h"

namespace HordeMelee
{
inline bool straightTarget(bool horde, bool ground, bool mobile)
{
	return horde || (ground && mobile);
}

enum class Claim { Free, Mobile, Blocked };

struct Overlap
{
	int count = 0;
	bool blocked = false;

	bool allows(int current) const
	{
		return !blocked && (count == 0 || count < current);
	}
};

template<class Lookup>
Overlap inspect(const CellReach::Footprint& area, int dx, int dy, Lookup lookup)
{
	Overlap result;
	const int end = area.radius + area.centered;
	for (int x = -area.radius; x < end; ++x)
		for (int y = -area.radius; y < end; ++y)
		{
			const Claim claim = lookup(area.x + dx + x, area.y + dy + y);
			result.count += claim != Claim::Free;
			result.blocked |= claim == Claim::Blocked;
		}
	return result;
}

struct Choice
{
	explicit Choice(const CellReach::Footprint& origin) : x(origin.x), y(origin.y), start(origin) {}

	bool consider(int dx, int dy, float candidate)
	{
		if (!(candidate > score))
			return false;
		x = start.x + dx;
		y = start.y + dy;
		score = candidate;
		return true;
	}

	int x;
	int y;
	float score = 0.0f;
	CellReach::Footprint start;
};
}
