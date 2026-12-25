#pragma once

#include "GameLogic/RouteGrid.h"

namespace CellRoute
{
inline constexpr int kStraightStep = 10;
inline constexpr int kDiagonalStep = 14;
inline constexpr int kPinchedStep = 24;
inline constexpr int kPinchedStepByEnd = 14;
inline constexpr int kPinchedEndReach = 2;
inline constexpr int kSolidBodyCellStep = 10;
inline constexpr int kOffRouteStep = 1000;

struct Mover
{
	PathfindReachRules::Footprint body;
	bool horde;
};

inline int heading(RouteGrid::Cell from, RouteGrid::Cell to)
{
	constexpr int ring[3][3] = {{5, 4, 3}, {6, 0, 2}, {7, 0, 1}};
	const int dx = (to.x > from.x) - (to.x < from.x);
	const int dy = (to.y > from.y) - (to.y < from.y);
	return ring[dx + 1][dy + 1];
}

inline int turnCost(RouteGrid::Cell before, RouteGrid::Cell from, RouteGrid::Cell to)
{
	constexpr int cost[] = {0, 4, 8, 16, 16};
	const int difference = (heading(from, to) - heading(before, from) + 8) % 8;
	return cost[std::min(difference, 8 - difference)];
}

template<class Map>
int stepCost(const Map& map, const Mover& mover, const RouteGrid::Cell* before, RouteGrid::Cell from, RouteGrid::Cell to,
	RouteGrid::Cell end, bool onRoute)
{
	int cost = from.x != to.x && from.y != to.y ? kDiagonalStep : kStraightStep;
	if (before)
		cost += turnCost(*before, from, to);
	if (!onRoute)
		cost += kOffRouteStep;
	if (RouteGrid::pinched(map, to))
		cost += RouteGrid::chebyshev(to, end) <= kPinchedEndReach ? kPinchedStepByEnd : kPinchedStep;
	cost += kSolidBodyCellStep *
		RouteGrid::countBodyCells(mover.body, to, [&](RouteGrid::Cell cell) { return RouteGrid::solid(map, cell); });
	return cost;
}
}
