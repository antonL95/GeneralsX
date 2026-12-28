#pragma once

#include <array>
#include <cmath>
#include <compare>
#include <cstdlib>
#include <functional>
#include <map>
#include <queue>
#include <tuple>
#include <vector>

#include "GameLogic/PathfindReachRules.h"

namespace GuardStepAside
{
constexpr float CELL_SIZE = 10.0f;
constexpr int MAX_REACHED_CELLS = 12000;

struct Cell
{
	int x = 0;
	int y = 0;

	auto operator<=>(const Cell&) const = default;
};

struct Point
{
	float x = 0.0f;
	float y = 0.0f;
};

enum class Ground
{
	Open,
	Building,
	Passage,
	Barrier,
	Closed,
};

struct CellFacts
{
	bool obstacle = false;
	bool wallOrGate = false;
	bool forbidden = false;
	bool passable = false;
};

inline Ground groundOf(const CellFacts& cell)
{
	if (!cell.obstacle)
		return cell.passable ? Ground::Open : Ground::Closed;
	if (!cell.wallOrGate && !cell.forbidden)
		return Ground::Building;
	return cell.passable ? Ground::Passage : Ground::Barrier;
}

struct Claim
{
	Cell cell;
	PathfindReachRules::Footprint body;
};

struct Request
{
	Point guard;
	PathfindReachRules::Footprint guardBody;
	Point newborn;
	PathfindReachRules::Footprint newbornBody;
	std::vector<Claim> claims;
};

inline bool isBuilding(Ground ground)
{
	return ground == Ground::Building || ground == Ground::Barrier;
}

inline bool isFree(Ground ground)
{
	return ground == Ground::Open || ground == Ground::Passage;
}

inline bool mayEnter(Ground ground)
{
	return isFree(ground) || ground == Ground::Building;
}

inline Cell cellAt(const Point& point)
{
	const PathfindReachRules::RestAlignment wholeCells{true};
	return {wholeCells.cell(point.x, CELL_SIZE), wholeCells.cell(point.y, CELL_SIZE)};
}

inline Point restingPoint(const Cell& cell, const PathfindReachRules::Footprint& body)
{
	const PathfindReachRules::RestAlignment rest{body.centered};
	return {rest.coordinate(cell.x, CELL_SIZE), rest.coordinate(cell.y, CELL_SIZE)};
}

inline int cellsAbove(const PathfindReachRules::Footprint& body)
{
	return body.radius + (body.centered ? 1 : 0);
}

inline bool bodiesShareACell(const Cell& a, const PathfindReachRules::Footprint& bodyA,
	const Cell& b, const PathfindReachRules::Footprint& bodyB)
{
	return a.x - bodyA.radius < b.x + cellsAbove(bodyB) && b.x - bodyB.radius < a.x + cellsAbove(bodyA) &&
		a.y - bodyA.radius < b.y + cellsAbove(bodyB) && b.y - bodyB.radius < a.y + cellsAbove(bodyA);
}

inline float clearance(const PathfindReachRules::Footprint& a, const PathfindReachRules::Footprint& b)
{
	const auto halfWidth = [](const PathfindReachRules::Footprint& body)
	{
		return body.radius * CELL_SIZE + (body.centered ? CELL_SIZE * 0.5f : 0.0f);
	};
	return halfWidth(a) + halfWidth(b) - CELL_SIZE * 0.25f;
}

inline bool isClearOf(const Point& place, const Point& other, float distance)
{
	return std::fabs(place.x - other.x) > distance || std::fabs(place.y - other.y) > distance;
}

template<class GroundAt>
int coveredCells(const Cell& cell, const PathfindReachRules::Footprint& body, Ground kind, const GroundAt& groundAt)
{
	int covered = 0;
	for (int x = cell.x - body.radius; x < cell.x + cellsAbove(body); ++x)
		for (int y = cell.y - body.radius; y < cell.y + cellsAbove(body); ++y)
			covered += groundAt(x, y) == kind;
	return covered;
}

template<class GroundAt>
bool isNarrow(const Cell& cell, const GroundAt& groundAt)
{
	int open = 0;
	int openStraight = 0;
	bool besideBuilding = false;
	for (int x = -1; x <= 1; ++x)
		for (int y = -1; y <= 1; ++y)
		{
			if (x == 0 && y == 0)
				continue;
			const Ground ground = groundAt(cell.x + x, cell.y + y);
			const bool straight = x == 0 || y == 0;
			open += isFree(ground);
			openStraight += straight && isFree(ground);
			besideBuilding = besideBuilding || (straight && isBuilding(ground));
		}
	return besideBuilding || openStraight < 2 || open < 4;
}

template<class GroundAt>
int groundCost(const Cell& cell, const PathfindReachRules::Footprint& body, const GroundAt& groundAt)
{
	constexpr int COVERED_BUILDING_CELL = 10;
	constexpr int INSIDE_BUILDING = 1100;
	constexpr int NARROW_CELL = 24;
	const int covered = COVERED_BUILDING_CELL *
		(coveredCells(cell, body, Ground::Building, groundAt) + coveredCells(cell, body, Ground::Barrier, groundAt));
	if (groundAt(cell.x, cell.y) == Ground::Building)
		return covered + INSIDE_BUILDING;
	return covered + (isNarrow(cell, groundAt) ? NARROW_CELL : 0);
}

struct Way
{
	int x;
	int y;
	int eighth;
};

constexpr std::array<Way, 8> WAYS = {{
	{0, -1, 6}, {0, 1, 2}, {-1, 0, 4}, {1, 0, 0},
	{1, 1, 1}, {1, -1, 7}, {-1, 1, 3}, {-1, -1, 5},
}};

inline int turnCost(int fromEighth, int toEighth)
{
	constexpr std::array<int, 5> COSTS = {0, 4, 8, 16, 16};
	const int apart = std::abs(fromEighth - toEighth);
	return COSTS[apart > 4 ? 8 - apart : apart];
}

template<class GroundAt>
bool canRestAt(const Cell& cell, const Request& request, const GroundAt& groundAt)
{
	if (coveredCells(cell, request.guardBody, Ground::Open, groundAt) !=
		(request.guardBody.radius + cellsAbove(request.guardBody)) * (request.guardBody.radius + cellsAbove(request.guardBody)))
		return false;
	for (const Claim& claim : request.claims)
		if (bodiesShareACell(cell, request.guardBody, claim.cell, claim.body))
			return false;
	const Point place = restingPoint(cell, request.guardBody);
	const float distance = clearance(request.guardBody, request.newbornBody);
	return isClearOf(place, request.guard, distance) && isClearOf(place, request.newborn, distance);
}

template<class GroundAt>
std::vector<Cell> findWay(const Request& request, const GroundAt& groundAt)
{
	struct Reached
	{
		Cell parent;
		int eighth = -1;
	};
	using Waiting = std::tuple<int, int, Cell>;

	const Cell start = cellAt(request.guard);
	std::map<Cell, Reached> reached{{start, {start, -1}}};
	std::priority_queue<Waiting, std::vector<Waiting>, std::greater<Waiting>> waiting;
	waiting.emplace(0, 0, start);
	int inserted = 0;
	bool found = false;
	int foundCost = 0;
	int foundDistance = 0;
	Cell goal;

	while (!waiting.empty() && inserted < MAX_REACHED_CELLS)
	{
		const auto [cost, order, cell] = waiting.top();
		waiting.pop();
		if (found && cost > foundCost)
			break;
		if (cell != start && canRestAt(cell, request, groundAt))
		{
			const int distance = (cell.x - start.x) * (cell.x - start.x) + (cell.y - start.y) * (cell.y - start.y);
			if (!found || distance < foundDistance)
			{
				goal = cell;
				foundDistance = distance;
			}
			found = true;
			foundCost = cost;
			continue;
		}

		const int arrival = reached.at(cell).eighth;
		std::array<bool, 8> fresh{};
		for (const Way& way : WAYS)
		{
			const bool diagonal = way.x != 0 && way.y != 0;
			if (diagonal && !fresh[(way.eighth + 1) % 8] && !fresh[(way.eighth + 7) % 8])
				continue;
			const Cell next{cell.x + way.x, cell.y + way.y};
			if (!mayEnter(groundAt(next.x, next.y)) || reached.contains(next))
				continue;
			const int step = (diagonal ? 14 : 10) + (arrival < 0 ? 0 : turnCost(arrival, way.eighth)) +
				groundCost(next, request.guardBody, groundAt);
			reached.emplace(next, Reached{cell, way.eighth});
			fresh[way.eighth] = true;
			waiting.emplace(cost + step, ++inserted, next);
		}
	}

	std::vector<Cell> way;
	if (!found)
		return way;
	for (Cell cell = goal; cell != start; cell = reached.at(cell).parent)
		way.insert(way.begin(), cell);
	return way;
}
}
