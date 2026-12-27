#pragma once

namespace LargeGroupBonusRules
{
struct Neighbour
{
	bool hasCountedMembers = false;
	bool carriesSameBonus = false;
	bool reachedSameBonus = false;
	bool reachedAnyBonus = false;
};

inline bool countsHorde(float centreDistance, float hordeCircleRadius, float radius)
{
	return centreDistance - hordeCircleRadius <= radius;
}

inline bool rubsOff(float centreDistance, float rubOffRadius, const Neighbour& neighbour)
{
	const bool reached = neighbour.carriesSameBonus ? neighbour.reachedSameBonus : neighbour.reachedAnyBonus;
	return centreDistance <= rubOffRadius && neighbour.hasCountedMembers && reached;
}
}
