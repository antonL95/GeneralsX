#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <vector>

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "WWMath/wwmath.h"

namespace
{
Real planarDistance(const Coord3D& a, const Coord3D& b)
{
	const Real dx = a.x - b.x;
	const Real dy = a.y - b.y;
	return WWMath::SqrtfOrigin(dx * dx + dy * dy);
}

std::vector<const Object*> producedHordes(const Object* producer)
{
	std::vector<const Object*> anchors;
	for (const Object* anchor = TheGameLogic->getFirstObject(); anchor; anchor = anchor->getNextObject())
		if (anchor->getProducerID() == producer->getID() && anchor->getContain() && HordeContain::get(anchor))
			anchors.push_back(anchor);
	return anchors;
}

void queueExitHandoff(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	const ThingTemplate* unit = TheThingFactory->findTemplate(ctx.argument, FALSE);
	ProductionUpdateInterface* production = source ? source->getProductionUpdateInterface() : nullptr;
	if (!source || !unit || !production)
		return;
	const PlayerIndex player = source->getControllingPlayer()->getPlayerIndex();
	GameMessage* select = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	select->friend_setPlayerIndex(player);
	select->appendBooleanArgument(TRUE);
	select->appendObjectIDArgument(source->getID());
	GameMessage* queue = TheMessageStream->appendMessage(GameMessage::MSG_QUEUE_UNIT_CREATE);
	queue->friend_setPlayerIndex(player);
	queue->appendIntegerArgument(unit->getTemplateID());
	queue->appendIntegerArgument(production->requestUniqueUnitID());
}

void moveExitHandoff(const RetailTestCommands::Context& ctx)
{
	Object* producer = ctx.requireObject();
	Coord3D destination = {0.0f, 0.0f, 0.0f};
	if (!producer || std::sscanf(ctx.argument, "%f,%f", &destination.x, &destination.y) < 2)
		return;
	const std::vector<const Object*> anchors = producedHordes(producer);
	if (anchors.empty())
		return;
	const PlayerIndex player = anchors.front()->getControllingPlayer()->getPlayerIndex();
	GameMessage* select = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	select->friend_setPlayerIndex(player);
	select->appendBooleanArgument(TRUE);
	for (const Object* anchor : anchors)
		select->appendObjectIDArgument(anchor->getID());
	GameMessage* move = TheMessageStream->appendMessage(GameMessage::MSG_DO_MOVETO);
	move->friend_setPlayerIndex(player);
	move->appendLocationArgument(destination);
}

void sampleExitHandoff(const RetailTestCommands::Context& ctx)
{
	Object* producer = ctx.requireObject();
	if (!producer)
		return;
	for (const Object* anchor : producedHordes(producer))
	{
		const HordeContain* horde = HordeContain::get(anchor);
		for (const Object* member : *horde->getContainedItemsList())
		{
			if (member->isEffectivelyDead() || horde->getMemberSlot(member->getID()) < 0)
				continue;
			const Coord3D slot = horde->getMemberPosition(member->getID(), FALSE);
			const AIUpdateInterface* ai = member->getAI();
			std::fprintf(stderr, "TEST exit-handoff %u %s %u state=%d slotdist=%.1f moved=%.1f pos=%.1f,%.1f pending=%d\n",
				ctx.frame, producer->getTemplate()->getName().str(), static_cast<unsigned>(member->getID()),
				ai ? static_cast<int>(ai->getCurrentStateID()) : -1, planarDistance(*member->getPosition(), slot),
				planarDistance(*anchor->getPosition(), *producer->getPosition()), member->getPosition()->x,
				member->getPosition()->y, horde->isPendingMember(member->getID()) ? 1 : 0);
		}
	}
}
}
#endif

namespace RetailTestCommands
{
void registerRetailExitHandoffTestCommands()
{
#if !RTS_GENERALS
	registerAction("exit-handoff-queue", queueExitHandoff);
	registerAction("exit-handoff-move", moveExitHandoff);
	registerAction("exit-handoff-sample", sampleExitHandoff);
#endif
}
}
