#pragma once

namespace HordeEntryRules
{
inline constexpr float ARRIVAL_DISTANCE = 1.0f;

inline constexpr bool usesMeleeSteps(bool foot, bool mounted, bool ground, bool melee)
{
	return (foot || mounted) && ground && melee;
}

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

template <class Id>
constexpr Id movementObstacle(bool entering, Id ignored, Id none)
{
	return entering ? ignored : none;
}

enum class EnterGoal
{
	WalkPoint,
	Centre,
	Keep,
	Entrance,
	Building
};

constexpr EnterGoal enterGoal(bool standingBack, bool hordeWalks, bool walkingIn, bool tunnel)
{
	if (hordeWalks)
		return standingBack ? EnterGoal::Keep : EnterGoal::WalkPoint;
	if (tunnel)
		return walkingIn ? EnterGoal::Centre : EnterGoal::Entrance;
	return standingBack ? EnterGoal::Keep : EnterGoal::Building;
}

template <class Point>
bool circleOverlapsCircle(const Point& centre, float radius, const Point& other, float otherRadius)
{
	const float dx = centre.x - other.x;
	const float dy = centre.y - other.y;
	const float reach = radius + otherRadius;
	return dx * dx + dy * dy <= reach * reach;
}

template <class Point>
bool circleOverlapsBox(const Point& centre, float radius, const Point& box, float cosine, float sine, float major, float minor)
{
	const float dx = centre.x - box.x;
	const float dy = centre.y - box.y;
	const float along = dx * cosine + dy * sine;
	const float across = dy * cosine - dx * sine;
	const float beyondAlong = (along < 0.0f ? -along : along) - major;
	const float beyondAcross = (across < 0.0f ? -across : across) - minor;
	const float gapAlong = beyondAlong > 0.0f ? beyondAlong : 0.0f;
	const float gapAcross = beyondAcross > 0.0f ? beyondAcross : 0.0f;
	return gapAlong * gapAlong + gapAcross * gapAcross <= radius * radius;
}

inline constexpr bool hasHordePlace(int inside, int reservedByOthers, int places)
{
	return places < 0 || inside + reservedByOthers < places;
}

inline constexpr bool refusedOrderMovesToBuilding(bool issuingOrder, bool ownBuilding, bool takesHordes)
{
	return issuingOrder && ownBuilding && takesHordes;
}

inline constexpr bool shouldAdmitPendingMember(bool hordeHasReceivedOrder, bool isExitingProduction)
{
	return hordeHasReceivedOrder && !isExitingProduction;
}

template <class Ceil>
float memberPayment(float bounty, float cashBack, float costFactor, Ceil ceil)
{
	const float base = ceil(bounty * cashBack);
	return base > 0.0f ? ceil(base * costFactor) : 0.0f;
}
}
