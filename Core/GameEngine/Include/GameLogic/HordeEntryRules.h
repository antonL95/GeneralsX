#pragma once

namespace HordeEntryRules
{
inline constexpr float ARRIVAL_DISTANCE = 1.0f;

template <class Point>
Point walkGoal(const Point& building, float cosine, float sine, const Point& offset)
{
	Point goal;
	goal.x = building.x + offset.x * cosine - offset.y * sine;
	goal.y = building.y + offset.x * sine + offset.y * cosine;
	goal.z = building.z;
	return goal;
}

template <class Point>
bool hasArrived(const Point& position, const Point& goal)
{
	const float dx = position.x - goal.x;
	const float dy = position.y - goal.y;
	return dx * dx + dy * dy <= ARRIVAL_DISTANCE * ARRIVAL_DISTANCE;
}
}
