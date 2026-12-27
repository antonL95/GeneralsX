#pragma once

#include "GameLogic/RouteGrid.h"

#include <vector>

namespace RouteFixtures
{
struct Box
{
	int x0;
	int y0;
	int x1;
	int y1;
};

struct Lane
{
	PathfindReachRules::Footprint body;
	bool horde;
	RouteGrid::Cell start;
	RouteGrid::Cell ordered;
	RouteGrid::Cell end;
	std::vector<Box> solid;
	std::vector<Box> pinched;
	std::vector<Box> own;
	std::vector<Box> enemy;
	std::vector<RouteGrid::Cell> blocks;
	std::vector<RouteGrid::Cell> corners;
	std::vector<RouteGrid::Cell> kept;
	std::vector<Box> idle = {};
};

struct Step
{
	RouteGrid::Cell before;
	RouteGrid::Cell from;
	RouteGrid::Cell to;
	int cost;
	bool turned;
	bool onRoute;
};

class Map
{
public:
	static constexpr int Size = 420;

	explicit Map(const Lane& lane)
		: m_solid(covered(lane.solid)), m_pinched(covered(lane.pinched)), m_own(covered(lane.own)),
		  m_enemy(covered(lane.enemy)), m_idle(covered(lane.idle))
	{
	}

	int width() const { return Size; }
	int height() const { return Size; }
	bool solid(RouteGrid::Cell cell) const { return m_solid[index(cell)]; }
	bool pinched(RouteGrid::Cell cell) const { return m_pinched[index(cell)]; }
	bool ownHorde(RouteGrid::Cell cell) const { return m_own[index(cell)]; }
	bool enemy(RouteGrid::Cell cell) const { return m_enemy[index(cell)]; }
	bool ownIdleSingle(RouteGrid::Cell cell) const { return m_idle[index(cell)]; }

private:
	static int index(RouteGrid::Cell cell) { return cell.y * Size + cell.x; }

	static std::vector<bool> covered(const std::vector<Box>& boxes)
	{
		std::vector<bool> cells(Size * Size);
		for (const Box& box : boxes)
			for (int y = box.y0; y <= box.y1; ++y)
				for (int x = box.x0; x <= box.x1; ++x)
					cells[index({x, y})] = true;
		return cells;
	}

	std::vector<bool> m_solid;
	std::vector<bool> m_pinched;
	std::vector<bool> m_own;
	std::vector<bool> m_enemy;
	std::vector<bool> m_idle;
};

inline std::vector<RouteGrid::Cell> expand(const std::vector<RouteGrid::Cell>& corners)
{
	std::vector<RouteGrid::Cell> cells;
	for (const RouteGrid::Cell& corner : corners)
	{
		while (!cells.empty() && cells.back() != corner)
		{
			const RouteGrid::Cell last = cells.back();
			cells.push_back({last.x + (corner.x > last.x) - (corner.x < last.x),
				last.y + (corner.y > last.y) - (corner.y < last.y)});
		}
		if (cells.empty())
			cells.push_back(corner);
	}
	return cells;
}
}
