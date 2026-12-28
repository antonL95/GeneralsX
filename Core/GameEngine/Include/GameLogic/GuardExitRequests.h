#pragma once

#include <algorithm>
#include <vector>

#include "GameLogic/GuardStepAside.h"

namespace GuardExitRequests
{
constexpr size_t MOST_ASKED = 2;

struct Sibling
{
	unsigned int id = 0;
	GuardStepAside::Point place;
	bool mayStepAside = false;
	bool isLeaving = false;
	bool isSteppingAside = false;
};

inline bool areBothListed(const std::vector<unsigned int>& spawned, unsigned int guard, unsigned int newborn)
{
	return std::find(spawned.begin(), spawned.end(), guard) != spawned.end() &&
		std::find(spawned.begin(), spawned.end(), newborn) != spawned.end();
}

inline std::vector<unsigned int> bornBefore(const std::vector<unsigned int>& spawned, unsigned int newborn)
{
	const auto self = std::find(spawned.begin(), spawned.end(), newborn);
	if (self == spawned.end())
		return {};
	return {spawned.begin(), self};
}

struct Requesters
{
	unsigned int latest = 0;
	unsigned int previous = 0;

	bool operator==(const Requesters&) const = default;
};

inline Requesters requestersAfter(const Requesters& held, unsigned int newborn, bool foundWay)
{
	return foundWay ? Requesters{newborn, held.latest} : held;
}

inline std::vector<GuardStepAside::Cell> exitLineTo(const GuardStepAside::Cell& destination, std::vector<GuardStepAside::Cell> cells)
{
	const auto end = std::find(cells.begin(), cells.end(), destination);
	if (end != cells.end())
		cells.erase(end + 1, cells.end());
	return cells;
}

inline bool standsOn(const GuardStepAside::Point& place, const std::vector<GuardStepAside::Cell>& cells)
{
	const PathfindReachRules::RestAlignment betweenCells{false};
	const int x = betweenCells.cell(place.x, GuardStepAside::CELL_SIZE);
	const int y = betweenCells.cell(place.y, GuardStepAside::CELL_SIZE);
	return std::any_of(cells.begin(), cells.end(), [x, y](const GuardStepAside::Cell& cell)
	{
		return (cell.x == x || cell.x == x - 1) && (cell.y == y || cell.y == y - 1);
	});
}

inline std::vector<unsigned int> choose(const std::vector<Sibling>& bornBefore, const std::vector<GuardStepAside::Cell>& exitLine)
{
	std::vector<unsigned int> asked;
	bool lineIsFree = true;
	for (auto sibling = bornBefore.rbegin(); sibling != bornBefore.rend(); ++sibling)
	{
		if (!standsOn(sibling->place, exitLine))
			continue;
		lineIsFree = false;
		if (asked.size() < MOST_ASKED && sibling->mayStepAside && (sibling->isLeaving || sibling->isSteppingAside))
			asked.push_back(sibling->id);
	}
	if (lineIsFree && !bornBefore.empty())
	{
		const Sibling& previous = bornBefore.back();
		if (previous.mayStepAside && previous.isLeaving && !previous.isSteppingAside)
			asked.push_back(previous.id);
	}
	return asked;
}
}
