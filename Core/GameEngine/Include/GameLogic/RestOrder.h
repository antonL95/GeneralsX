#pragma once

#include "Common/LogicRate.h"
#include "GameLogic/PathfindReachRules.h"
#include <optional>

struct RestOrder
{
	using Point = PathfindReachRules::ClaimPoint;

	LogicRate::RestSource source = LogicRate::RestSource::None;
	Point start{};
	bool endSet = false;
	Point end{};
	Point ordered{};
	bool separate = false;
	Point firstGoal{};
	enum class PathRequest : unsigned char { None, Accepted, Refused };
	unsigned int orderFrame = 0;
	PathRequest request = PathRequest::None;
	unsigned int requestFrame = 0;
	Point requested{};

	void notePathRequest(bool accepted, unsigned int frame, Point goal)
	{
		if (request == PathRequest::Accepted)
			return;
		request = accepted ? PathRequest::Accepted : PathRequest::Refused;
		requestFrame = frame;
		requested = goal;
	}

	std::optional<Point> claimedEnd(bool waitingForPath, unsigned int frame, std::optional<Point> pathEnd) const
	{
		if (waitingForPath)
			return request == PathRequest::Accepted && requestFrame == orderFrame && frame == orderFrame
				? std::optional<Point>(requested) : std::nullopt;
		return request == PathRequest::Refused ? std::nullopt : pathEnd;
	}

	void begin(LogicRate::RestSource from, Point position, Point goal, bool separateMove, unsigned int frame = 0)
	{
		*this = {};
		orderFrame = frame;
		source = from;
		start = position;
		firstGoal = goal;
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
		const Point march = marchTo(pathEnd);
		const float dx = pathEnd.x - start.x;
		const float dy = pathEnd.y - start.y;
		return LogicRate::largeRectangleRestOffset(source, march.x, march.y, dx * dx + dy * dy);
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
		const Point goal = separate ? firstGoal : orderedFor(pathEnd);
		return {goal.x - start.x, goal.y - start.y};
	}
};
