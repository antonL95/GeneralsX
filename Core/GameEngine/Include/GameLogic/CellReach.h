#pragma once

namespace CellReach
{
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
};
}
