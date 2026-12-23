#pragma once

#include <array>

namespace PathfindReachRules
{
struct Footprint
{
	int radius;
	bool centered;
};

inline Footprint footprint(float radius, float pathDiameter, float cellSize, int maxRadius)
{
	float diameter = pathDiameter > 0.0f ? pathDiameter : 2.0f * radius;
	if (diameter > cellSize && diameter < 2.0f * cellSize)
		diameter = 2.0f * cellSize;
	int cells = static_cast<int>(diameter / cellSize + 0.3f);
	if (cells == 0)
		cells = 1;
	if (cells / 2 > maxRadius)
		return {maxRadius, true};
	return {cells / 2, (cells & 1) != 0};
}

struct ProbeOffset
{
	int dx;
	int dy;
};

inline bool shouldAcceptPerimeterCell(bool isObstacle)
{
	return !isObstacle;
}

inline std::array<ProbeOffset, 8> perimeterProbeOffsets(int offset)
{
	return {{
		{offset, 0},
		{-offset, 0},
		{0, offset},
		{0, -offset},
		{offset, offset},
		{-offset, offset},
		{offset, -offset},
		{-offset, -offset},
	}};
}
}
