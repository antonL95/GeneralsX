#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "Common/LogicRate.h"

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

inline Footprint monsterClaimFootprint(float radius, float pathDiameter, float cellSize)
{
	return footprint(radius, pathDiameter, cellSize, 4);
}

struct RestAlignment
{
	bool centered = false;

	int cell(float position, float cellSize) const
	{
		return static_cast<int>(std::floor((centered ? 0.0f : 0.5f) + position / cellSize));
	}

	float coordinate(int index, float cellSize) const
	{
		return (index + (centered ? 0.5f : 0.05f)) * cellSize;
	}
};

inline RestAlignment restAlignment(const Footprint& shape, float pathDiameter, float cellSize, float boxHalfWidth)
{
	if (boxHalfWidth <= 0.0f)
		return {shape.centered};
	return {shape.centered && footprint(boxHalfWidth, pathDiameter, cellSize, 2).centered};
}

inline Footprint flightDestinationFootprint(float radius, float pathDiameter, float cellSize)
{
	return footprint(radius, pathDiameter, cellSize, 4);
}

struct GoalShape
{
	int radius = 0;
	bool centered = false;
	bool aircraft = false;
	int layer = 0;
	bool ground = false;
	bool cornerRest = false;

	static GoalShape onGround(const Footprint& body, const RestAlignment& rest, int layer, bool ground)
	{
		return {body.radius, body.centered, false, layer, ground, body.centered && !rest.centered};
	}

	bool operator==(const GoalShape&) const = default;

	float coordinate(int index, float cellSize) const
	{
		return RestAlignment{centered && !cornerRest}.coordinate(index, cellSize);
	}

	template<class F>
	void visit(int x, int y, F cell) const
	{
		const int above = radius + int(centered);
		for (int i = x - radius; i < x + above; ++i)
			for (int j = y - radius; j < y + above; ++j)
				cell(i, j);
	}

	template<class F>
	void transfer(F field)
	{
		field(radius);
		field(centered);
		field(aircraft);
		field(layer);
		field(ground);
		field(cornerRest);
	}
};

inline float restInside(float position, const GoalShape& shape, float cellSize, float low, float high)
{
	const auto below = [](float value)
	{
		const int cell = static_cast<int>(value);
		return static_cast<float>(cell) > value ? cell - 1 : cell;
	};
	const float share = shape.centered ? 0.5f : 0.05f;
	int first = -below(share - low / cellSize);
	int last = below(high / cellSize - share);
	while (shape.coordinate(first, cellSize) <= low)
		++first;
	while (shape.coordinate(last, cellSize) >= high)
		--last;
	const int cell = below(position / cellSize + (shape.centered ? 0.0f : 0.5f));
	return shape.coordinate(std::clamp(cell, first, std::max(first, last)), cellSize);
}

inline float stepInside(float next, float current, float low, float high)
{
	const float lowest = std::nextafter(low, high);
	const float highest = std::nextafter(high, low);
	return std::clamp(next, std::min(lowest, current), std::max(highest, current));
}

inline bool keepExactDestination(bool human, bool single, bool plainGround, bool plainFlight)
{
	return human && single && !plainGround && !plainFlight;
}

struct ClaimPoint
{
	float x;
	float y;
};

struct CellSpan
{
	int low;
	int high;
};

inline CellSpan playerClaimSpan(float radius, float cellSize)
{
	constexpr float EDGE_TOLERANCE = 4.0f;
	const int cells = static_cast<int>(std::floor((2.0f * radius + EDGE_TOLERANCE) / cellSize));
	const int low = -(cells / 2);
	return {low, low + cells - 1};
}

struct HordeBody
{
	bool rectangle = false;
	float circle = 0.0f;
	float pathDiameter = 0.0f;
};

inline CellSpan scriptClaimSpan(const HordeBody& body, float radius, float cellSize)
{
	if (body.rectangle)
		return playerClaimSpan(radius, cellSize);
	const Footprint shape = footprint(body.circle, body.pathDiameter, cellSize, 4);
	return {-shape.radius, shape.centered ? shape.radius : shape.radius - 1};
}

inline float claimBearing(ClaimPoint march)
{
	constexpr float TWELFTH_OF_A_TURN = 0.52359878f;
	const int twelfth = LogicRate::marchTwelfth(march.x, march.y);
	return static_cast<float>(twelfth > 6 ? twelfth - 12 : twelfth) * TWELFTH_OF_A_TURN;
}

inline float marchBearing(ClaimPoint march, float facing)
{
	return march.x == 0.0f && march.y == 0.0f ? facing : claimBearing(march);
}

inline bool keepsSeparatePlaces(bool held, bool stepsOutOfTheWay)
{
	return held && stepsOutOfTheWay;
}

struct ClaimWindow
{
	int left;
	int bottom;
	int width;
	int height;
};

inline bool seatsCanReach(ClaimPoint center, float seatReach, const ClaimWindow& window, float cellSize)
{
	constexpr float LARGEST_BODY_IN_CELLS = 4.0f;
	const float reach = seatReach + LARGEST_BODY_IN_CELLS * cellSize;
	return center.x + reach >= window.left * cellSize && center.x - reach <= (window.left + window.width) * cellSize &&
		center.y + reach >= window.bottom * cellSize && center.y - reach <= (window.bottom + window.height) * cellSize;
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
void reserveClaim(ClaimPoint point, Footprint shape, RestAlignment rest, float cellSize, Mark mark)
{
	const int x = rest.cell(point.x, cellSize);
	const int y = rest.cell(point.y, cellSize);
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
