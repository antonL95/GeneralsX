#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/Path.h"

namespace
{
void logHc0016Turn(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject();
	if (!object)
		return;
	const Coord3D& position = *object->getPosition();
	const AIUpdateInterface* ai = object->getAI();
	const Locomotor* locomotor = ai ? ai->getCurLocomotor() : nullptr;
	const char* role = HordeContain::get(object) ? "anchor" : "unit";
	const Path* path = ai ? ai->getPath() : nullptr;
	const ClosestPointOnPathInfo* cached = path ? path->getCachedPointOnPath() : nullptr;
	const Coord3D goal = cached ? cached->posOnPath : position;
	std::fprintf(stderr, "TEST hc0016-turn %u %s %u %.9g %.9g %.9g %d %d %d %.9g %.9g %d\n",
		ctx.frame, role, static_cast<unsigned>(object->getID()), position.x, position.y, object->getOrientation(),
		locomotor ? static_cast<int>(locomotor->getAppearance()) : -1,
		ai && ai->getCurLocomotorSetType() == LOCOMOTORSET_MOUNTED,
		ai && ai->isMoving(),
		goal.x, goal.y, cached != nullptr);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailHc0016TurnTestCommands()
{
#if !RTS_GENERALS
	registerAction("hc0016-turn-probe", logHc0016Turn);
#endif
}
}
