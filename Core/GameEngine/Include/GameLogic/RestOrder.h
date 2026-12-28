#pragma once

#include "Common/LogicRate.h"
#include "GameLogic/PathfindReachRules.h"

struct RestOrder
{
	using Point = PathfindReachRules::ClaimPoint;

	LogicRate::RestSource source = LogicRate::RestSource::None;
	Point start{};
	bool endSet = false;
	Point end{};
	Point ordered{};
	bool separate = false;

	void begin(LogicRate::RestSource from, Point position, bool separateMove)
	{
		*this = {};
		source = from;
		start = position;
		separate = separateMove;
	}

	void receiveOrder(bool stepsOutOfTheWay)
	{
		if (PathfindReachRules::keepsSeparatePlaces(separate, stepsOutOfTheWay))
			return;
		source = LogicRate::RestSource::None;
		endSet = false;
		separate = false;
	}

	bool endsAt(Point pathEnd) const
	{
		return endSet && pathEnd.x == end.x && pathEnd.y == end.y;
	}

	LogicRate::RestOffset offsetFor(Point pathEnd) const
	{
		if (endsAt(pathEnd))
			return {0.0f, 0.0f};
		return LogicRate::largeRectangleRestOffset(source, start.x, start.y, pathEnd.x, pathEnd.y);
	}

	void adoptEnd(Point orderedEnd, Point pathEnd)
	{
		ordered = orderedEnd;
		end = pathEnd;
		endSet = true;
	}

	Point orderedFor(Point pathEnd) const
	{
		return endsAt(pathEnd) ? ordered : pathEnd;
	}

	Point endWhileSteppingAside(Point requested) const
	{
		return endSet ? end : requested;
	}

	Point marchTo(Point pathEnd) const
	{
		const Point goal = orderedFor(pathEnd);
		return {goal.x - start.x, goal.y - start.y};
	}
};
