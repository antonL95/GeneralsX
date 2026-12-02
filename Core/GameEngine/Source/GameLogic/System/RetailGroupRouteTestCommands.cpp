#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#if !RTS_GENERALS
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/TerrainLogic.h"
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

std::vector<Object*> listedUnits(const RetailTestCommands::Context& ctx, Object* first)
{
	std::vector<Object*> units = {first};
	const std::string targets = ctx.argument;
	size_t begin = 0;
	while (begin < targets.size())
	{
		const size_t end = targets.find(',', begin);
		const std::string spec = targets.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
		if (Object* unit = ctx.findTarget(std::string_view(spec), true))
			units.push_back(unit);
		if (end == std::string::npos)
			break;
		begin = end + 1;
	}
	return units;
}

void teamFollow(const RetailTestCommands::Context& ctx)
{
	Object* first = ctx.requireObject();
	if (!first)
		return;
	const std::vector<Object*> units = listedUnits(ctx, first);
	Team* team = TheTeamFactory->createTemporaryTeam(const_cast<TeamPrototype*>(first->getTeam()->getPrototype()));
	for (Object* unit : units)
		unit->setTemporaryTeam(team);
	auto* action = newInstance(ScriptAction)(ScriptAction::TEAM_FOLLOW_WAYPOINTS);
	action->getParameter(0)->friend_setString("<This Team>");
	action->getParameter(1)->friend_setString("MapScriptAttackPath");
	action->getParameter(2)->friend_setInt(1);
	TheScriptEngine->friend_executeAction(action, team);
	deleteInstance(action);
	std::fprintf(stderr, "TEST group-route team-follow frame=%u units=%d\n", ctx.frame, static_cast<Int>(units.size()));
}

void teamRelease(const RetailTestCommands::Context& ctx)
{
	Object* first = ctx.requireObject();
	Player* player = first ? first->getControllingPlayer() : nullptr;
	if (!player || !player->getDefaultTeam() || first->getTeam() == player->getDefaultTeam())
		return;
	Team* team = first->getTeam();
	for (Object* unit : listedUnits(ctx, first))
		unit->setTemporaryTeam(player->getDefaultTeam());
	if (!team->hasAnyObjects())
		deleteInstance(team);
}

void teamFollowOffsetProbe(const RetailTestCommands::Context& ctx)
{
	Object* unit = ctx.requireObject();
	AIUpdateInterface* ai = unit ? unit->getAI() : nullptr;
	const Coord3D* goal = pathEnd(ai);
	const Waypoint* waypoint = nullptr;
	for (const char* name : {"AOR_Random Waypoint_03", "AOR_Random Waypoint_01"})
	{
		const Waypoint* point = TheTerrainLogic->getWaypointByName(name);
		if (!goal || !point || point->getPathLabel1() != "MapScriptAttackPath")
			continue;
		const auto distance = [goal](const Waypoint* candidate) {
			return sqr(candidate->getLocation()->x - goal->x) + sqr(candidate->getLocation()->y - goal->y);
		};
		if (!waypoint || distance(point) < distance(waypoint))
			waypoint = point;
	}
	if (!waypoint || !goal)
	{
		std::fprintf(stderr, "TEST group-route follow-offset frame=%u object=%s:%d waypoint=0\n", ctx.frame,
			unit ? unit->getTemplate()->getName().str() : "-", ctx.ordinal);
		return;
	}
	const double dx = goal->x - waypoint->getLocation()->x;
	const double dy = goal->y - waypoint->getLocation()->y;
	std::fprintf(stderr, "TEST group-route follow-offset frame=%u object=%s:%d tagged=%d offset=%.1f state=%d\n", ctx.frame,
		unit->getTemplate()->getName().str(), ctx.ordinal, unit->getFormationID() != NO_FORMATION_ID,
		std::sqrt(dx * dx + dy * dy), static_cast<Int>(ai->getCurrentStateID()));
}

void selectionAttackMove(const RetailTestCommands::Context& ctx)
{
	if (!ctx.hasPosition)
		return;
	const Coord3D destination = ctx.groundLocation();
	GameMessage* order = TheMessageStream->appendMessage(GameMessage::MSG_DO_ATTACKMOVETO);
	order->appendLocationArgument(destination);
	std::fprintf(stderr, "TEST group-route attackmove frame=%u to=%.0f,%.0f\n", ctx.frame, destination.x, destination.y);
}

void attackStateProbe(const RetailTestCommands::Context& ctx)
{
	const Object* unit = ctx.requireObject();
	const AIUpdateInterface* ai = unit ? unit->getAI() : nullptr;
	if (!ai)
		return;
	Coord2D slot;
	unit->getFormationOffset(&slot);
	const HordeAIUpdate* horde = dynamic_cast<const HordeAIUpdate*>(ai);
	const Bool attackMove = horde ? horde->hasAttackOrder() : ai->getAIStateType() == AI_ATTACK_MOVE_TO;
	std::fprintf(stderr, "TEST group-route attack-state frame=%u object=%s:%d along=%.1f lateral=%.1f attackmove=%d horde=%d state=%d x=%.0f y=%.0f\n",
		ctx.frame, unit->getTemplate()->getName().str(), ctx.ordinal, slot.x, slot.y, attackMove, horde != nullptr,
		static_cast<Int>(ai->getAIStateType()), unit->getPosition()->x, unit->getPosition()->y);
}

void healthProbe(const RetailTestCommands::Context& ctx)
{
	const Object* unit = ctx.requireObject();
	if (!unit || !unit->getBodyModule())
		return;
	std::fprintf(stderr, "TEST group-route health frame=%u object=%s:%d health=%.1f max=%.1f\n", ctx.frame,
		unit->getTemplate()->getName().str(), ctx.ordinal, unit->getBodyModule()->getHealth(), unit->getBodyModule()->getMaxHealth());
}
#endif
}

namespace RetailTestCommands
{
void registerRetailGroupRouteTestCommands()
{
#if !RTS_GENERALS
	registerAction("group-route-heading", headingProbe);
	registerAction("group-route-team-follow", teamFollow);
	registerAction("group-route-follow-offset", teamFollowOffsetProbe);
	registerAction("group-route-team-release", teamRelease);
	registerAction("group-route-attackmove", selectionAttackMove);
	registerAction("group-route-attack-state", attackStateProbe);
	registerAction("group-route-health", healthProbe);
#endif
}
}
