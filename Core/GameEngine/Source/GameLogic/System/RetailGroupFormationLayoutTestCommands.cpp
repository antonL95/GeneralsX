#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <string>

#if !RTS_GENERALS
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/TerrainLogic.h"
#endif

namespace
{
#if !RTS_GENERALS
void printSlot(const RetailTestCommands::Context& ctx, const char* kind, const Object* unit, const Coord3D* reference)
{
	Coord2D offset;
	unit->getFormationOffset(&offset);
	const AIUpdateInterface* ai = unit->getAI();
	const Coord3D* goal = ai ? ai->getGoalPosition() : nullptr;
	Real goalX = 0.0f;
	Real goalY = 0.0f;
	if (goal && reference)
	{
		goalX = goal->x - reference->x;
		goalY = goal->y - reference->y;
	}
	std::fprintf(stderr, "TEST group-layout %s frame=%u object=%s:%d tagged=%d along=%.1f lateral=%.1f goal=%.1f,%.1f state=%d\n",
		kind, ctx.frame, unit->getTemplate()->getName().str(), ctx.ordinal, unit->getFormationID() != NO_FORMATION_ID,
		offset.x, offset.y, goalX, goalY, unit->getAI() ? static_cast<Int>(unit->getAI()->getCurrentStateID()) : -1);
}

void slotProbe(const RetailTestCommands::Context& ctx)
{
	const Object* unit = ctx.requireObject();
	if (!unit)
		return;
	const Coord3D destination = ctx.groundLocation();
	printSlot(ctx, "slot", unit, ctx.hasPosition ? &destination : nullptr);
}

const Waypoint* closestLabelledPoint(const Coord3D& position)
{
	const Waypoint* start = TheTerrainLogic->getWaypointByName("AOR_Random Waypoint_03");
	const Waypoint* end = TheTerrainLogic->getWaypointByName("AOR_Random Waypoint_01");
	if (!start || !end || start->getPathLabel1() != "MapScriptAttackPath" || end->getPathLabel1() != "MapScriptAttackPath")
		return nullptr;
	const auto distance = [&](const Waypoint* point) {
		return sqr(point->getLocation()->x - position.x) + sqr(point->getLocation()->y - position.y);
	};
	return distance(start) < distance(end) ? start : end;
}

void scriptLayout(const RetailTestCommands::Context& ctx)
{
	Object* first = ctx.requireObject();
	if (!first)
		return;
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
	const Int type = ScriptEngine::findRotwkActionByRetailIndex(545);
	const Template* definition = type >= 0 ? TheScriptEngine->getActionTemplate(type) : nullptr;
	if (!definition || definition->m_internalName != "TEAM_ATTACK_MOVE_FOLLOW_WAYPOINTS" || definition->getNumParameters() != 4)
	{
		std::fprintf(stderr, "TEST group-layout script frame=%u action=0\n", ctx.frame);
		return;
	}
	Team* original = first->getTeam();
	Team* team = TheTeamFactory->createTemporaryTeam(const_cast<TeamPrototype*>(original->getPrototype()));
	for (Object* unit : units)
		unit->setTemporaryTeam(team);
	auto* action = newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(type));
	action->getParameter(0)->friend_setString("<This Team>");
	action->getParameter(1)->friend_setString("MapScriptAttackPath");
	action->getParameter(2)->friend_setInt(0);
	action->getParameter(3)->friend_setInt(1);
	TheScriptEngine->friend_executeAction(action, team);
	deleteInstance(action);
	for (Object* unit : units)
		unit->setTemporaryTeam(original);
	deleteInstance(team);
	std::fprintf(stderr, "TEST group-layout script frame=%u action=1 units=%d\n", ctx.frame, static_cast<Int>(units.size()));
}

void scriptSlotProbe(const RetailTestCommands::Context& ctx)
{
	const Object* unit = ctx.requireObject();
	if (!unit)
		return;
	const Coord3D* goal = unit->getAI() ? unit->getAI()->getGoalPosition() : nullptr;
	const Waypoint* point = goal ? closestLabelledPoint(*goal) : nullptr;
	printSlot(ctx, "script-slot", unit, point ? point->getLocation() : nullptr);
}
#endif
}

namespace RetailTestCommands
{
void registerRetailGroupFormationLayoutTestCommands()
{
#if !RTS_GENERALS
	registerAction("group-layout-slot", slotProbe);
	registerAction("group-layout-script", scriptLayout);
	registerAction("group-layout-script-slot", scriptSlotProbe);
#endif
}
}
