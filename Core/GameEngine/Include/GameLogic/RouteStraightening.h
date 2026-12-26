#pragma once

#include "GameLogic/CellRoute.h"

namespace RouteStraightening
{
template<class Map>
bool lineClear(const Map& map, const CellRoute::Mover& mover, RouteGrid::Cell from, RouteGrid::Cell to)
{
	const bool small = mover.body.radius == 1 && !mover.body.centered;
	const auto clear = [&](RouteGrid::Cell cell) {
		const auto held = [&](RouteGrid::Cell covered) {
			if (RouteGrid::solid(map, covered))
				return true;
			if (mover.horde)
				return cell != from && CellRoute::enemyAt(map, covered);
			return RouteGrid::inBounds(map, covered) && map.ownHorde(covered);
		};
		if (small)
			return !held(cell) && !RouteGrid::pinched(map, cell);
		if (mover.horde)
			return !CellRoute::solidUnderBody(map, mover.body, cell) &&
				(cell == from || !CellRoute::enemyUnderBody(map, mover.body, cell));
		return !RouteGrid::anyBodyCell(mover.body, cell, held);
	};
	return clear(from) && RouteGrid::walkLine(from, to, clear);
}

template<class Map>
void keptCells(const Map& map, const CellRoute::Mover& mover, const std::vector<RouteGrid::Cell>& path,
	std::vector<RouteGrid::Cell>& kept)
{
	kept.clear();
	const std::size_t last = path.empty() ? 0 : path.size() - 1;
	for (std::size_t anchor = 0; anchor < last;)
	{
		std::size_t next = anchor + 1;
		while (next < last && lineClear(map, mover, path[anchor], path[next + 1]))
			++next;
		if (next < last)
			kept.push_back(path[next]);
		anchor = next;
	}
}
}
