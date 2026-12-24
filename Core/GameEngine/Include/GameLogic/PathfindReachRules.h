#pragma once

#include <array>
#include <cmath>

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

inline Footprint movementFootprint(float radius, float pathDiameter, float cellSize, bool horde)
{
	auto shape = footprint(radius, pathDiameter, cellSize, horde ? 4 : 2);
	if (shape.radius > 2)
		shape.radius = 2;
	return shape;
}

inline Footprint flightDestinationFootprint(float radius, float pathDiameter, float cellSize)
{
	return footprint(radius, pathDiameter, cellSize, 4);
}

struct ClaimPoint
{
	float x;
	float y;
};

inline int rectangleHighY(float minorRadius, float cellSize)
{
	return static_cast<int>(std::ceil(minorRadius / cellSize)) - 1;
}

inline ClaimPoint memberClaim(ClaimPoint destination, ClaimPoint anchor, ClaimPoint member)
{
	return {destination.x + (member.x - anchor.x), destination.y + (member.y - anchor.y)};
}

inline bool blocksClaim(bool heavyMover, bool heavyOwner)
{
	return !heavyMover || heavyOwner;
}

template<class Mark>
void reserveClaim(ClaimPoint point, Footprint shape, float cellSize, Mark mark)
{
	const float bias = shape.centered ? 0.0f : 0.5f;
	const int x = static_cast<int>(std::floor(point.x / cellSize + bias));
	const int y = static_cast<int>(std::floor(point.y / cellSize + bias));
	const int end = shape.radius + (shape.centered ? 1 : 0);
	for (int j = -shape.radius; j < end; ++j)
		for (int i = -shape.radius; i < end; ++i)
			mark(x + i, y + j);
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
