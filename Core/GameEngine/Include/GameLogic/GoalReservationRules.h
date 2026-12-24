#pragma once

#include "GameLogic/PathfindReachRules.h"

namespace GoalReservationRules
{
inline bool keepGroundGoal(const PathfindReachRules::GoalShape& previous, const PathfindReachRules::GoalShape& next)
{
	return !previous.aircraft && previous.layer == next.layer;
}

inline bool plainFlight(bool primaryMove, bool temporaryMove)
{
	return primaryMove && !temporaryMove;
}

inline bool leavesFlightGoal(bool attackFlight, bool displaced)
{
	return attackFlight && displaced;
}
}
