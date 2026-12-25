#pragma once

#include "GameLogic/PathfindReachRules.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace RouteGrid
{
struct Cell
{
	int x;
	int y;

	bool operator==(const Cell&) const = default;
};

inline constexpr int BlockSize = 16;

inline Cell blockOf(Cell cell)
{
	return {cell.x / BlockSize, cell.y / BlockSize};
}

inline int chebyshev(Cell a, Cell b)
{
	return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y));
}

inline int estimate(Cell a, Cell b)
{
	const int dx = std::abs(a.x - b.x);
	const int dy = std::abs(a.y - b.y);
	return 10 * std::max(dx, dy) + 4 * std::min(dx, dy);
}

inline int squareRoot(std::int64_t value)
{
	std::int64_t root = 0;
	for (std::int64_t bit = std::int64_t{1} << 31; bit > 0; bit >>= 1)
		if ((root + bit) * (root + bit) <= value)
			root += bit;
	return static_cast<int>(root);
}

inline int distance(Cell a, Cell b)
{
	const std::int64_t dx = a.x - b.x;
	const std::int64_t dy = a.y - b.y;
	const std::int64_t squared = 100 * (dx * dx + dy * dy);
	const std::int64_t root = squareRoot(squared);
	return static_cast<int>(squared - root * root > root ? root + 1 : root);
}

template<class Map>
bool inBounds(const Map& map, Cell cell)
{
	return cell.x >= 0 && cell.y >= 0 && cell.x < map.width() && cell.y < map.height();
}

template<class Map>
bool solid(const Map& map, Cell cell)
{
	return !inBounds(map, cell) || map.solid(cell);
}

template<class Map>
bool pinched(const Map& map, Cell cell)
{
	return inBounds(map, cell) && map.pinched(cell);
}

template<class Visit>
bool walkLine(Cell from, Cell to, Visit visit)
{
	const int dx = std::abs(to.x - from.x);
	const int dy = std::abs(to.y - from.y);
	const bool alongX = dx >= dy;
	const int length = alongX ? dx : dy;
	const int rise = alongX ? dy : dx;
	const int stepX = to.x >= from.x ? 1 : -1;
	const int stepY = to.y >= from.y ? 1 : -1;
	int error = length / 2;
	Cell cell = from;
	for (int step = 0; step < length; ++step)
	{
		error += rise;
		const bool across = error >= length;
		if (across)
			error -= length;
		if (alongX || across)
			cell.x += stepX;
		if (!alongX || across)
			cell.y += stepY;
		if (!visit(cell))
			return false;
	}
	return true;
}

template<class Visit>
bool anyBodyCell(const PathfindReachRules::Footprint& body, Cell center, Visit visit)
{
	const int above = body.radius + int(body.centered);
	for (int x = center.x - body.radius; x < center.x + above; ++x)
		for (int y = center.y - body.radius; y < center.y + above; ++y)
			if (visit(Cell{x, y}))
				return true;
	return false;
}

template<class Visit>
int countBodyCells(const PathfindReachRules::Footprint& body, Cell center, Visit visit)
{
	int count = 0;
	anyBodyCell(body, center, [&](Cell cell) {
		count += visit(cell) ? 1 : 0;
		return false;
	});
	return count;
}
}
