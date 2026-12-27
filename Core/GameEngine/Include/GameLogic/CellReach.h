#pragma once

#include <algorithm>

namespace CellReach
{
inline int standingCellReach(float rawAttackRange, float cellSize, float (*ceilFn)(float))
{
	if (rawAttackRange <= 0.0f || cellSize <= 0.0f)
		return 0;
	return static_cast<int>(ceilFn(rawAttackRange / cellSize));
}

inline int meleeCellReach(float rawAttackRange, float cellSize, float (*ceilFn)(float))
{
	const int cells = standingCellReach(rawAttackRange, cellSize, ceilFn);
	return cells > 1 ? cells - 1 : 0;
}

inline bool structureReachApplies(bool hordeMember, float speed)
{
	return hordeMember || speed == 0.0f;
}

struct CellSpan
{
	int first;
	int last;
};

inline CellSpan interiorCells(float center, float extent, float size, float (*floorFn)(float), float (*ceilFn)(float))
{
	if (size <= 0.0f)
		return {0, -1};
	return {static_cast<int>(floorFn((center - extent) / size - 0.5f)) + 1,
		static_cast<int>(ceilFn((center + extent) / size - 0.5f)) - 1};
}

inline CellSpan coveredCells(float center, float extent, float size, float (*floorFn)(float), float (*ceilFn)(float))
{
	if (size <= 0.0f)
		return {0, -1};
	return {static_cast<int>(floorFn((center - extent) / size)),
		static_cast<int>(ceilFn((center + extent) / size)) - 1};
}

enum class StructureCells
{
	Covered,
	Interior,
	CoveredAlongside,
};

struct Footprint
{
	int x;
	int y;
	int radius;
	bool centered;

	bool isSingleCell() const
	{
		return radius == 1 && !centered;
	}

	bool within(const Footprint& other, int reach) const
	{
		const int span = radius + other.radius + reach;
		return other.x - x <= span + centered && x - other.x <= span + other.centered &&
			other.y - y <= span + centered && y - other.y <= span + other.centered;
	}

	bool withinCellBounds(int minX, int maxX, int minY, int maxY, int reach) const
	{
		const int padLow = radius + (centered ? 1 : 0);
		const int padHigh = radius + 1;
		const int excessX = std::max({0, minX - x - padLow, x - maxX - padHigh});
		const int excessY = std::max({0, minY - y - padLow, y - maxY - padHigh});
		const int limit = reach * reach + (reach >= 2 ? 1 : 0);
		return excessX * excessX + excessY * excessY <= limit;
	}

	bool sharesEdgeWithCellBounds(int minX, int maxX, int minY, int maxY) const
	{
		const int lowX = x - radius;
		const int highX = x + radius - (centered ? 0 : 1);
		const int lowY = y - radius;
		const int highY = y + radius - (centered ? 0 : 1);
		const bool overX = minX <= highX && maxX >= lowX;
		const bool overY = minY <= highY && maxY >= lowY;
		const bool nextX = minX <= highX + 1 && maxX >= lowX - 1;
		const bool nextY = minY <= highY + 1 && maxY >= lowY - 1;
		return (overX && nextY) || (overY && nextX);
	}
};

inline bool meleeUnitContact(const Footprint& attacker, const Footprint& victim, float speed, int standingReach)
{
	return attacker.within(victim, speed == 0.0f ? standingReach : 0);
}

inline constexpr int kUnitFootprintCap = 2;
inline constexpr int kMemberVictimCap = 4;

inline bool wideContact(const Footprint& attacker, const Footprint& victim, float speed, int standingReach,
	bool inWeaponRange)
{
	return attacker.within(victim, 0) || (inWeaponRange && meleeUnitContact(attacker, victim, speed, standingReach));
}

inline int uncappedFootprintRadius(float boundingRadius, float cellSize, float (*floorFn)(float))
{
	if (cellSize <= 0.0f)
		return 0;
	return static_cast<int>(floorFn(2.0f * boundingRadius / cellSize + 0.3f)) / 2;
}

inline bool exceedsFootprintCap(float boundingRadius, float cellSize, float (*floorFn)(float), int maxRadius)
{
	return cellSize > 0.0f && uncappedFootprintRadius(boundingRadius, cellSize, floorFn) > maxRadius;
}

inline bool memberMeleeContact(const Footprint& member, const Footprint& victim, float rawAttackRange, float cellSize,
	float (*ceilFn)(float))
{
	return member.within(victim, meleeCellReach(rawAttackRange, cellSize, ceilFn));
}

inline bool memberStationaryMeleeContact(const Footprint& member, const Footprint& victim)
{
	return member.within(victim, 0);
}

inline bool slowRiderContact(const Footprint& rider, const Footprint& victim)
{
	return rider.within(victim, 1);
}

struct ContactGoal
{
	bool found;
	float x;
	float y;
};

template<class Touches>
ContactGoal firstContactCell(float fromX, float fromY, float toX, float toY, float size,
	float (*floorFn)(float), float (*sqrtFn)(float), Touches touches)
{
	const float dx = toX - fromX;
	const float dy = toY - fromY;
	const float length = sqrtFn(dx * dx + dy * dy);
	if (size <= 0.0f || length <= 0.0f)
		return {false, 0.0f, 0.0f};
	const int steps = static_cast<int>(length);
	for (int step = 0; step <= steps; ++step)
	{
		const float along = static_cast<float>(step) / length;
		const int x = static_cast<int>(floorFn((fromX + dx * along) / size + 0.5f));
		const int y = static_cast<int>(floorFn((fromY + dy * along) / size + 0.5f));
		if (touches(x, y))
			return {true, x * size + 0.5f, y * size + 0.5f};
	}
	return {false, 0.0f, 0.0f};
}
}
