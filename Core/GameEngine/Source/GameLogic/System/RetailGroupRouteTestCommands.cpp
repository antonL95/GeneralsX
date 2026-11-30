#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#if !RTS_GENERALS
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#endif

namespace
{
#if !RTS_GENERALS
const Coord3D* pathEnd(AIUpdateInterface* ai)
{
	Path* path = ai ? ai->getPath() : nullptr;
	return path && path->getLastNode() ? path->getLastNode()->getPosition() : nullptr;
}

void headingProbe(const RetailTestCommands::Context& ctx)
{
	Object* unit = ctx.requireObject();
	AIUpdateInterface* ai = unit ? unit->getAI() : nullptr;
	if (!ai || !ctx.hasPosition)
		return;
	const Coord3D destination = ctx.groundLocation();
	Coord2D slot;
	unit->getFormationOffset(&slot);
	const Int routeSize = ai->friend_getWaypointGoalPathSize();
	const Coord3D* goal = routeSize > 0 ? ai->friend_getGoalPathPosition(routeSize - 1) : pathEnd(ai);
	if (!goal)
	{
		std::fprintf(stderr, "TEST group-route heading frame=%u object=%s:%d path=0\n", ctx.frame,
			unit->getTemplate()->getName().str(), ctx.ordinal);
		return;
	}
	const double goalX = goal->x - destination.x;
	const double goalY = goal->y - destination.y;
	double degrees = (std::atan2(goalY, goalX) - std::atan2(slot.y, slot.x)) * 180.0 / PI;
	while (degrees > 180.0)
		degrees -= 360.0;
	while (degrees <= -180.0)
		degrees += 360.0;
	std::fprintf(stderr, "TEST group-route heading frame=%u object=%s:%d tagged=%d along=%.1f lateral=%.1f heading=%.0f route=%d end=%.0f,%.0f\n",
		ctx.frame, unit->getTemplate()->getName().str(), ctx.ordinal, unit->getFormationID() != NO_FORMATION_ID,
		slot.x, slot.y, degrees, routeSize, goal->x, goal->y);
}
#endif
}

namespace RetailTestCommands
{
void registerRetailGroupRouteTestCommands()
{
#if !RTS_GENERALS
	registerAction("group-route-heading", headingProbe);
#endif
}
}
