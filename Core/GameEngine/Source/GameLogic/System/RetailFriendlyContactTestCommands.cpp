#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/ThingTemplate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"

namespace
{
void probeFriendlyContact(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	AIUpdateInterface* ai = object ? object->getAI() : nullptr;
	if (!ai)
		return;

	const Coord3D& position = *object->getPosition();
	const PhysicsBehavior* physics = object->getPhysics();
	Object* requester = ctx.findTarget(FALSE);
	std::fprintf(stderr, "TEST friendly-contact %u %s %d x=%.3f y=%.3f angle=%.4f speed=%.4f blocked=%d stuck=%d state=%d yield=%d health=%.2f\n",
		ctx.frame, object->getTemplate()->getName().str(), ctx.ordinal, position.x, position.y, object->getOrientation(),
		physics ? physics->getVelocityMagnitude() : 0.0f, ai->getNumFramesBlocked(),
		static_cast<int>(ai->isBlockedAndStuck()), static_cast<int>(ai->getCurrentStateID()),
		static_cast<int>(requester && ai->isMovingAwayFrom(requester)),
		object->getBodyModule() ? object->getBodyModule()->getHealth() : 0.0f);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailFriendlyContactTestCommands()
{
#if !RTS_GENERALS
	registerAction("friendly-contact-probe", probeFriendlyContact);
#endif
}
}
