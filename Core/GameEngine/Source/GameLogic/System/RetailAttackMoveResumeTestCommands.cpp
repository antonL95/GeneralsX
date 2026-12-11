#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>

#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Object.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <string_view>
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/ContainModule.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/PhysicsUpdate.h"

namespace
{
void probe(const RetailTestCommands::Context& ctx)
{
	const Object* anchor = ctx.requireObject(true);
	const HordeContain* horde = HordeContain::get(anchor);
	if (!horde || !anchor->getAI())
		return;

	const AIUpdateInterface* ai = anchor->getAI();
	const Coord3D& position = *anchor->getPosition();
	const Coord3D& goal = *ai->getGoalPosition();
	std::fprintf(stderr, "TEST attack-move-resume %u %.2f %.2f %d %d %.2f %.2f\n", ctx.frame,
		position.x, position.y, ctx.findTarget(true) != nullptr, static_cast<int>(ai->getCurrentStateID()), goal.x, goal.y);
}
}

namespace
{
namespace PathNeighbour
{
namespace
{
Bool hasSuffix(std::string_view text, std::string_view suffix)
{
	return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix;
}

void setGoal(const RetailTestCommands::Context& ctx)
{
	Object* owner = ctx.requireObject();
	if (!owner || !ctx.hasPosition)
		return;
	TheAI->pathfinder()->updateGoal(owner, &ctx.position, owner->getLayer());
}

void kill(const RetailTestCommands::Context& ctx)
{
	if (Object* object = ctx.requireObject(TRUE))
		object->kill();
}

void nudge(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	if (!object || !ctx.hasPosition)
		return;
	Coord3D position = *object->getPosition();
	position.x = ctx.position.x;
	position.y = ctx.position.y;
	object->setPosition(&position);
}

void printCheck(const RetailTestCommands::Context& ctx, const Object* mover, const Coord3D& to)
{
	const std::string_view name = ctx.argument;
	const Bool withPreviousCell = !hasSuffix(name, "-none");
	const Bool attackSearch = name.find("-attack") != std::string_view::npos;
	const Pathfinder::NeighbourCheck check =
		TheAI->pathfinder()->checkNeighbourForTest(mover, to, withPreviousCell, attackSearch);
	std::fprintf(stderr,
		"TEST path-neighbour %u %s passable=%d allies=%d moving=%d goal=%d enemy=%d cost=%u from=%d,%d to=%d,%d radius=%d center=%d\n",
		ctx.frame, ctx.argument, static_cast<int>(check.passable), check.allies, static_cast<int>(check.allyMoving),
		static_cast<int>(check.goal), static_cast<int>(check.enemy), check.cost,
		check.from.x, check.from.y, check.to.x, check.to.y, check.radius, static_cast<int>(check.center));
}

void probe(const RetailTestCommands::Context& ctx)
{
	Object* mover = ctx.requireObject();
	if (!mover || !ctx.hasPosition)
		return;
	printCheck(ctx, mover, ctx.position);
}

const Object* nearestMate(const Object* mover)
{
	const Object* horde = mover->getContainedBy();
	const ContainModuleInterface* contain = horde ? horde->getContain() : nullptr;
	if (!contain)
		return nullptr;
	const Object* nearest = nullptr;
	Real best = 0.0f;
	for (const Object* member : *contain->getContainedItemsList())
	{
		if (member == mover)
			continue;
		const Real dx = member->getPosition()->x - mover->getPosition()->x;
		const Real dy = member->getPosition()->y - mover->getPosition()->y;
		const Real distance = dx * dx + dy * dy;
		if (!nearest || distance < best || (distance == best && member->getID() < nearest->getID()))
		{
			nearest = member;
			best = distance;
		}
	}
	return nearest;
}

Object* firstMember(const Object* horde)
{
	const ContainModuleInterface* contain = horde ? horde->getContain() : nullptr;
	if (!contain)
		return nullptr;
	Object* first = nullptr;
	for (Object* member : *contain->getContainedItemsList())
		if (!first || member->getID() < first->getID())
			first = member;
	return first;
}

void routeProbe(const RetailTestCommands::Context& ctx)
{
	const Object* horde = ctx.requireObject();
	const ContainModuleInterface* contain = horde ? horde->getContain() : nullptr;
	if (!contain)
		return;
	const HordeContain* formation = HordeContain::get(horde);
	std::vector<ObjectID> routed;
	size_t turning = 0;
	for (const Object* member : *contain->getContainedItemsList())
		if (const AIUpdateInterface* ai = member->getAI(); ai && ai->hasMemberRoute())
		{
			routed.push_back(member->getID());
			HordeContain::FormationGoal goal;
			if (formation && formation->getFormationGoal(member, goal) && goal.turnInPlace)
				++turning;
		}
	std::sort(routed.begin(), routed.end());
	std::string ids;
	for (const ObjectID id : routed)
		ids += (ids.empty() ? "" : ",") + std::to_string(id);
	std::fprintf(stderr, "TEST path-member-routes %u %s routes=%zu members=%s turning=%zu\n", ctx.frame, ctx.argument, routed.size(),
		ids.empty() ? "-" : ids.c_str(), turning);
}

void mateProbe(const RetailTestCommands::Context& ctx)
{
	Object* mover = firstMember(ctx.requireObject());
	const Object* mate = mover ? nearestMate(mover) : nullptr;
	if (!mate)
		return;
	const Real dx = mate->getPosition()->x - mover->getPosition()->x;
	const Real dy = mate->getPosition()->y - mover->getPosition()->y;
	const Real length = std::sqrt(dx * dx + dy * dy);
	Coord3D to = *mover->getPosition();
	to.x = mate->getPosition()->x;
	to.y = mate->getPosition()->y;
	const AIUpdateInterface* ai = mate->getAI();
	std::fprintf(stderr, "TEST path-mate %u %s mover=%u mate=%u mate-moving=%d at=%.1f,%.1f to=%.1f,%.1f distance=%.1f\n", ctx.frame, ctx.argument,
		mover->getID(), mate->getID(), static_cast<int>(ai && ai->isMoving()), mover->getPosition()->x, mover->getPosition()->y, to.x, to.y, length);
	printCheck(ctx, mover, to);
}
}

void registerActions()
{
	using namespace RetailTestCommands;
	registerAction("path-goal-set", setGoal);
	registerAction("path-neighbour-probe", probe);
	registerAction("path-mate-probe", mateProbe);
	registerAction("path-member-routes", routeProbe);
	registerAction("path-kill", kill);
	registerAction("path-nudge", nudge);
}
}

namespace WaypointFormation
{
namespace
{
void sampleWaypointFormation(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject(true);
	const AIUpdateInterface* ai = object ? object->getAI() : nullptr;
	if (!ai)
		return;

	const Locomotor* locomotor = ai->getCurLocomotor();
	const PhysicsBehavior* physics = object->getPhysics();
	const Coord3D velocity = physics ? *physics->getVelocity() : Coord3D{};
	std::fprintf(stderr, "TEST waypoint-formation %u %s %d %d %d %.6f\n", ctx.frame,
		object->getTemplate()->getName().str(), ai->friend_getCurrentGoalPathIndex(),
		static_cast<Int>(ai->isFollowingRetailGroupRoute()), static_cast<Int>(locomotor && locomotor->getWaitForFormation()),
		velocity.x * velocity.x + velocity.y * velocity.y);
}
}

void registerActions()
{
	using namespace RetailTestCommands;
	registerAction("waypoint-formation-sample", sampleWaypointFormation);
}
}
}

namespace RetailTestCommands
{
void registerRetailAttackMoveResumeTestCommands()
{
	registerAction("attack-move-resume-probe", probe);
	PathNeighbour::registerActions();
	WaypointFormation::registerActions();
}
}
