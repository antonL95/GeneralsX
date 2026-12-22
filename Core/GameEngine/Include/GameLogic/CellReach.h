#pragma once

namespace CellReach
{
inline int meleeCellReach(float rawAttackRange, float cellSize, float (*ceilFn)(float))
{
	if (rawAttackRange <= 0.0f || cellSize <= 0.0f)
		return 0;
	return static_cast<int>(ceilFn(rawAttackRange / cellSize));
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

struct Footprint
{
	int x;
	int y;
	int radius;
	bool centered;

	bool within(const Footprint& other, int reach) const
	{
		const int span = radius + other.radius + reach;
		return other.x - x <= span + centered && x - other.x <= span + other.centered &&
			other.y - y <= span + centered && y - other.y <= span + other.centered;
	}

	bool withinCellBounds(int minX, int maxX, int minY, int maxY, int reach) const
	{
		const int pad = radius + reach;
		return minX - x <= pad + centered && x - maxX <= pad + 1 &&
			minY - y <= pad + centered && y - maxY <= pad + 1;
	}
};
}
