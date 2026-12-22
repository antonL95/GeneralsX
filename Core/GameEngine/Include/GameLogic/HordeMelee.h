#pragma once

#include "GameLogic/CellReach.h"

namespace HordeMelee
{
inline bool walkMemberGoal(bool idle, bool followingMembers)
{
	return idle && followingMembers;
}

inline bool checkArrival(bool idle, bool followingMembers, bool moving)
{
	return moving && walkMemberGoal(idle, followingMembers);
}

struct Overlap
{
	int count = 0;
	bool blocked = false;

	void addOwner(bool container, bool immobile)
	{
		if (container)
			return;
		++count;
		blocked |= immobile;
	}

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
			const Overlap cell = lookup(area.x + dx + x, area.y + dy + y);
			result.count += cell.count;
			result.blocked |= cell.blocked;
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
