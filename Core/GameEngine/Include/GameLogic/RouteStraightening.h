#pragma once

#include "GameLogic/CellRoute.h"

namespace RouteStraightening
{
enum class IdleSingles { Block, Pass };

inline bool isSmall(const CellRoute::Mover& mover)
{
	return mover.body.radius == 1 && !mover.body.centered;
}

template<class Map>
bool lineClear(const Map& map, const CellRoute::Mover& mover, RouteGrid::Cell from, RouteGrid::Cell to,
	IdleSingles idleSingles = IdleSingles::Block)
{
	const bool small = isSmall(mover);
	const bool minded = small && !mover.horde && idleSingles == IdleSingles::Block;
	const auto clear = [&](RouteGrid::Cell cell) {
		const auto held = [&](RouteGrid::Cell covered) {
			if (RouteGrid::solid(map, covered))
				return true;
			if (mover.horde)
				return cell != from && CellRoute::enemyAt(map, covered);
			return RouteGrid::inBounds(map, covered) &&
				(map.ownHorde(covered) || (minded && map.ownIdleSingle(covered)));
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
std::size_t endOfFirstRun(const Map& map, const CellRoute::Mover& mover, const std::vector<RouteGrid::Cell>& path)
{
	const RouteGrid::Cell stride = {path[1].x - path[0].x, path[1].y - path[0].y};
	std::size_t end = 1;
	while (end + 1 < path.size() && path[end + 1] == RouteGrid::Cell{path[end].x + stride.x, path[end].y + stride.y} &&
		lineClear(map, mover, path[0], path[end + 1], IdleSingles::Pass))
		++end;
	return end;
}

template<class Map>
void keptCells(const Map& map, const CellRoute::Mover& mover, const std::vector<RouteGrid::Cell>& path,
	std::vector<RouteGrid::Cell>& kept)
{
	kept.clear();
	const std::size_t last = path.empty() ? 0 : path.size() - 1;
	for (std::size_t anchor = 0; anchor < last;)
	{
		std::size_t next = anchor == 0 && isSmall(mover) && !mover.horde ? endOfFirstRun(map, mover, path) : anchor + 1;
		while (next < last && lineClear(map, mover, path[anchor], path[next + 1]))
			++next;
		if (next < last)
			kept.push_back(path[next]);
		anchor = next;
	}
}
}
