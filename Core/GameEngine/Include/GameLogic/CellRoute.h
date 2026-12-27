#pragma once

#include "GameLogic/RouteGrid.h"
#include "GameLogic/RouteHeap.h"

#include <vector>

namespace CellRoute
{
inline constexpr int kStraightStep = 10;
inline constexpr int kDiagonalStep = 14;
inline constexpr int kPinchedStep = 24;
inline constexpr int kPinchedStepByEnd = 14;
inline constexpr int kPinchedEndReach = 2;
inline constexpr int kSolidBodyCellStep = 10;
inline constexpr int kOffRouteStep = 1000;
inline constexpr int kOwnHordeCellStep = 8;
inline constexpr int kBlockStep = 320;
inline constexpr int kWalkStep = 5;
inline constexpr int kWalkSpacing = 4;
inline constexpr int kPopLimit = 17000;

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
bool enemyAt(const Map& map, RouteGrid::Cell cell)
{
	return RouteGrid::inBounds(map, cell) && map.enemy(cell);
}

template<class Map>
bool solidUnderBody(const Map& map, const PathfindReachRules::Footprint& body, RouteGrid::Cell center)
{
	const auto scan = [&] {
		return RouteGrid::anyBodyCell(body, center, [&](RouteGrid::Cell covered) { return RouteGrid::solid(map, covered); });
	};
	if constexpr (requires { map.rememberSolidUnderBody(body, center, scan); })
		return map.rememberSolidUnderBody(body, center, scan);
	else
		return scan();
}

template<class Map>
bool enemyUnderBody(const Map& map, const PathfindReachRules::Footprint& body, RouteGrid::Cell center)
{
	const auto scan = [&] {
		return RouteGrid::anyBodyCell(body, center, [&](RouteGrid::Cell covered) { return enemyAt(map, covered); });
	};
	if constexpr (requires { map.rememberEnemyUnderBody(body, center, scan); })
		return map.rememberEnemyUnderBody(body, center, scan);
	else
		return scan();
}

template<class Map>
int standingCost(const Map& map, const Mover& mover, RouteGrid::Cell cell)
{
	if (!mover.horde)
		return 0;
	return kOwnHordeCellStep * RouteGrid::countBodyCells(mover.body, cell, [&](RouteGrid::Cell covered) {
		return RouteGrid::inBounds(map, covered) && map.ownHorde(covered);
	});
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
	return cost + standingCost(map, mover, to);
}

class Search
{
public:
	template<class Map>
	const std::vector<RouteGrid::Cell>& find(const Map& map, const Mover& mover, RouteGrid::Cell start, RouteGrid::Cell end,
		const std::vector<RouteGrid::Cell>& blocks)
	{
		return findFirst(map, mover, start, end, blocks, [&](RouteGrid::Cell cell) { return cell == end; });
	}

	template<class Map, class Accept>
	const std::vector<RouteGrid::Cell>& findFirst(const Map& map, const Mover& mover, RouteGrid::Cell start,
		RouteGrid::Cell end, const std::vector<RouteGrid::Cell>& blocks, Accept accept)
	{
		prepare(map.width(), map.height(), end);
		number(blocks);
		if (!RouteGrid::inBounds(map, start))
			return m_path;
		list(start, 0, kNoCell);
		m_open.push({RouteGrid::estimate(start, end), indexOf(start)});
		for (int popped = 0; popped < kPopLimit && !m_open.empty(); ++popped)
		{
			const RouteGrid::Cell here = cellAt(m_open.pop().cell);
			if (accept(here))
			{
				collectPath(here);
				break;
			}
			walk(map, mover, here);
			expand(map, mover, here);
		}
		m_gaveUp = m_path.empty() && !m_open.empty();
		if (m_gaveUp)
			collectStraightRun(map, mover, start);
		return m_path;
	}

	bool gaveUp() const { return m_gaveUp; }
	int costOf(RouteGrid::Cell cell) const { return listed(cell) ? m_nodes[indexOf(cell)].cost : -1; }
	int looked() const { return m_looked; }

private:
	static constexpr int kNoCell = -1;
	static constexpr int kOffRoute = -1;

	struct Node
	{
		std::uint32_t search;
		int cost;
		int from;
	};

	struct Offset
	{
		int x;
		int y;
	};

	void prepare(int width, int height, RouteGrid::Cell end)
	{
		m_width = width;
		m_height = height;
		m_end = end;
		m_nodes.resize(static_cast<std::size_t>(width) * height);
		if (++m_search == 0)
		{
			std::fill(m_nodes.begin(), m_nodes.end(), Node{});
			m_search = 1;
		}
		m_open.clear();
		m_path.clear();
		m_looked = 0;
		m_gaveUp = false;
	}

	int indexOf(RouteGrid::Cell cell) const { return cell.y * m_width + cell.x; }
	RouteGrid::Cell cellAt(int index) const { return {index % m_width, index / m_width}; }
	bool listed(RouteGrid::Cell cell) const { return m_nodes[indexOf(cell)].search == m_search; }

	void list(RouteGrid::Cell cell, int cost, int from)
	{
		m_looked += !listed(cell);
		m_nodes[indexOf(cell)] = {m_search, cost, from};
	}

	void number(const std::vector<RouteGrid::Cell>& blocks)
	{
		m_blocksAcross = m_width / RouteGrid::BlockSize + 1;
		m_numbers.assign(static_cast<std::size_t>(m_blocksAcross) * (m_height / RouteGrid::BlockSize + 1), kOffRoute);
		m_count = static_cast<int>(blocks.size());
		if (blocks.empty())
			return;
		m_endBlock = blocks.back();
		for (int at = 0; at < m_count; ++at)
			m_numbers[blocks[at].y * m_blocksAcross + blocks[at].x] = at;
	}

	int numberOf(RouteGrid::Cell cell) const
	{
		const RouteGrid::Cell block = RouteGrid::blockOf(cell);
		return m_numbers[block.y * m_blocksAcross + block.x];
	}

	bool onRoute(RouteGrid::Cell cell) const { return m_count == 0 || numberOf(cell) != kOffRoute; }

	int blockTerm(RouteGrid::Cell cell) const
	{
		if (m_count == 0 || RouteGrid::blockOf(cell) == m_endBlock)
			return 0;
		const int at = numberOf(cell);
		return kBlockStep * (at == kOffRoute ? m_count + 1 : m_count - at);
	}

	void open(RouteGrid::Cell cell, int cost, RouteGrid::Cell from)
	{
		list(cell, cost, indexOf(from));
		m_open.push({cost + RouteGrid::estimate(cell, m_end) + blockTerm(cell), indexOf(cell)});
	}

	template<class Map>
	bool blocked(const Map& map, const Mover& mover, RouteGrid::Cell cell) const
	{
		return RouteGrid::solid(map, cell) || (mover.horde && enemyUnderBody(map, mover.body, cell));
	}

	template<class Map>
	void walk(const Map& map, const Mover& mover, RouteGrid::Cell here)
	{
		if (here.x % kWalkSpacing || here.y % kWalkSpacing)
			return;
		RouteGrid::Cell previous = here;
		RouteGrid::walkLine(here, m_end, [&](RouteGrid::Cell cell) {
			if (!onRoute(cell) || blocked(map, mover, cell) || RouteGrid::pinched(map, cell) || enemyAt(map, cell))
				return false;
			if (listed(cell) && m_nodes[indexOf(cell)].from != indexOf(here))
				return false;
			open(cell, m_nodes[indexOf(previous)].cost + kWalkStep + standingCost(map, mover, cell), previous);
			previous = cell;
			return true;
		});
	}

	template<class Map>
	void expand(const Map& map, const Mover& mover, RouteGrid::Cell here)
	{
		constexpr Offset neighbours[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {-1, -1}, {1, -1}};
		const auto passable = [&](Offset offset) {
			const RouteGrid::Cell cell{here.x + offset.x, here.y + offset.y};
			return !blocked(map, mover, cell) && !listed(cell);
		};
		const bool east = passable({1, 0});
		const bool north = passable({0, 1});
		const bool west = passable({-1, 0});
		const bool south = passable({0, -1});
		const Node node = m_nodes[indexOf(here)];
		const RouteGrid::Cell before = node.from == kNoCell ? here : cellAt(node.from);
		for (const Offset& offset : neighbours)
		{
			const RouteGrid::Cell cell{here.x + offset.x, here.y + offset.y};
			if (blocked(map, mover, cell) || listed(cell))
				continue;
			if (offset.x && offset.y && !(offset.x > 0 ? east : west) && !(offset.y > 0 ? north : south))
				continue;
			const int step = stepCost(map, mover, node.from == kNoCell ? nullptr : &before, here, cell, m_end, onRoute(cell));
			open(cell, node.cost + step, here);
		}
	}

	template<class Map>
	bool cutsClosedCorner(const Map& map, const Mover& mover, RouteGrid::Cell from, RouteGrid::Cell to) const
	{
		return from.x != to.x && from.y != to.y && blocked(map, mover, {to.x, from.y}) &&
			blocked(map, mover, {from.x, to.y});
	}

	template<class Map>
	void collectStraightRun(const Map& map, const Mover& mover, RouteGrid::Cell start)
	{
		m_path.push_back(start);
		RouteGrid::walkLine(start, m_end, [&](RouteGrid::Cell cell) {
			if (blocked(map, mover, cell) || enemyAt(map, cell) || cutsClosedCorner(map, mover, m_path.back(), cell))
				return false;
			m_path.push_back(cell);
			return true;
		});
	}

	void collectPath(RouteGrid::Cell end)
	{
		for (int at = indexOf(end); at != kNoCell; at = m_nodes[at].from)
			m_path.push_back(cellAt(at));
		std::reverse(m_path.begin(), m_path.end());
	}

	RouteHeap m_open;
	std::vector<Node> m_nodes;
	std::vector<RouteGrid::Cell> m_path;
	RouteGrid::Cell m_end{};
	std::vector<int> m_numbers;
	RouteGrid::Cell m_endBlock{};
	int m_width = 0;
	int m_height = 0;
	int m_blocksAcross = 0;
	int m_count = 0;
	int m_looked = 0;
	bool m_gaveUp = false;
	std::uint32_t m_search = 0;
};
}
