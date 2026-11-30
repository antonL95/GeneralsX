#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/MessageStream.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"

namespace
{
void orderEnter(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	if (!object || !ctx.target)
		return;
	GameMessage* selection = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	selection->appendBooleanArgument(TRUE);
	selection->appendObjectIDArgument(object->getID());
	GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_ENTER);
	message->appendObjectIDArgument(object->getID());
	message->appendObjectIDArgument(ctx.target->getID());
}

void printEnterState(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.findObject();
	if (!object)
		return;
	const AIUpdateInterface* ai = object->getAI();
	const Object* container = object->getContainedBy();
	const Coord3D& position = *object->getPosition();
	std::fprintf(stderr, "TEST castle-stand-back-enter frame=%u name=%s:%d pos=%.1f,%.1f contained=%u wait=%u standback=%d moving=%d path=%d state=%d\n",
		ctx.frame, object->getTemplate()->getName().str(), ctx.ordinal, position.x, position.y,
		container ? static_cast<unsigned>(container->getID()) : 0u,
		ai ? static_cast<unsigned>(ai->getApproachWaitUntil()) : 0u, ai && ai->isEnterStandingBack() ? 1 : 0, ai && ai->isMoving() ? 1 : 0,
		ai && ai->getPath() ? 1 : 0, ai ? static_cast<int>(ai->getAIStateType()) : -1);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailCastleStandBackTestCommands()
{
#if !RTS_GENERALS
	registerAction("castle-stand-back-enter", orderEnter);
	registerAction("castle-stand-back-enter-state", printEnterState);
#endif
}
}
