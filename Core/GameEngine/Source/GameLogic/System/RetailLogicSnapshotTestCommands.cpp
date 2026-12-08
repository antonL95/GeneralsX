#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <cstring>

#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicSnapshot.h"
#include "GameLogic/Object.h"

namespace
{
Object* findLowestSnapshotObject(const LogicSnapshot& snapshot)
{
	Object* lowest = nullptr;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isDestroyed())
			continue;
		if (!snapshot.find(static_cast<uint32_t>(obj->getID())).has_value())
			continue;
		if (!lowest || obj->getID() < lowest->getID())
			lowest = obj;
	}
	return lowest;
}

void inspectLogicSnapshot(const RetailTestCommands::Context& ctx)
{
	const LogicSnapshot& snapshot = TheGameLogic->getLogicSnapshot();
	const bool named = ctx.targetName && ctx.targetName[0] != '\0' && std::strcmp(ctx.targetName, "-") != 0;
	const Object* obj = named ? ctx.findObject() : findLowestSnapshotObject(snapshot);
	if (!obj)
		return;
	const auto pair = snapshot.find(static_cast<uint32_t>(obj->getID()));
	if (!pair.has_value())
		return;
	std::fprintf(stderr, "TEST logic-snapshot frame=%u id=%u previous=%u current=%u no_previous=%d\n",
		ctx.frame,
		static_cast<unsigned>(obj->getID()),
		static_cast<unsigned>(pair->previous->frame),
		static_cast<unsigned>(pair->current->frame),
		pair->current->noPrevious ? 1 : 0);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailLogicSnapshotTestCommands()
{
#if !RTS_GENERALS
	registerAction("logic-snapshot", inspectLogicSnapshot);
#endif
}
}
