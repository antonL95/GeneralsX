#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <cstring>
#include <memory>

#include "Common/FramePacer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicSnapshot.h"
#include "GameLogic/Module/RetailTransportTeleportModules.h"
#include "GameLogic/Object.h"

namespace
{
Object* findLowestSnapshotObject(const LogicSnapshot& snapshot)
{
	Object* lowest = nullptr;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isDestroyed() || obj->isEffectivelyDead())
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

void printClientFrames(const RetailTestCommands::Context& ctx)
{
	auto remaining = std::make_shared<int>(ctx.ordinal);
	RetailTestCommands::watchClientFrames([remaining]()
	{
		if (*remaining <= 0)
			return false;
		--*remaining;
		std::fprintf(stderr, "TEST client-frame logic=%u phase=%.3f\n",
			TheGameLogic->getFrame(),
			static_cast<double>(TheFramePacer->getLogicFramePhase()));
		return *remaining > 0;
	});
}

void teleportLogicSnapshotObject(const RetailTestCommands::Context& ctx)
{
	const LogicSnapshot& snapshot = TheGameLogic->getLogicSnapshot();
	const bool named = ctx.targetName && ctx.targetName[0] != '\0' && std::strcmp(ctx.targetName, "-") != 0;
	Object* obj = named ? ctx.findObject() : findLowestSnapshotObject(snapshot);
	if (!obj)
		return;
	Coord3D dest = *obj->getPosition();
	dest.x += 100.0f;
	retailTeleportObjectWithMembers(obj, dest);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailLogicSnapshotTestCommands()
{
#if !RTS_GENERALS
	registerAction("logic-snapshot", inspectLogicSnapshot);
	registerAction("logic-snapshot-teleport", teleportLogicSnapshotObject);
	registerAction("client-frames", printClientFrames);
#endif
}
}
