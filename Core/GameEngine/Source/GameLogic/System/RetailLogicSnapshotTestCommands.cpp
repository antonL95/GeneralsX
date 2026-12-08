#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "Common/FramePacer.h"
#include "GameClient/Drawable.h"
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

void probeInterpolation(const RetailTestCommands::Context& ctx)
{
	const Object* obj = ctx.findObject();
	if (!obj)
		return;
	const ObjectID id = obj->getID();
	auto remaining = std::make_shared<long>(std::strtol(ctx.argument, nullptr, 10));
	RetailTestCommands::watchClientFrames([id, remaining]()
	{
		if (*remaining <= 0)
			return false;
		--*remaining;
		const Object* object = TheGameLogic->findObjectByID(id);
		if (!object)
			return false;
		const Drawable* drawable = object->getDrawable();
		const auto pair = TheGameLogic->getLogicSnapshot().find(static_cast<uint32_t>(id));
		if (!drawable || !pair.has_value())
		{
			std::fprintf(stderr, "TEST interp frame=%u id=%u missing drawable=%d snapshot=%d\n",
				TheGameLogic->getFrame(), static_cast<unsigned>(id), drawable ? 1 : 0, pair.has_value() ? 1 : 0);
			return *remaining > 0;
		}
		const Real phase = TheFramePacer->getLogicFramePhase();
		const Matrix3D blended = drawable->getInterpolatedTransform(phase);
		char turret[96] = "";
		Real angle = 0.0f;
		Real pitch = 0.0f;
		if (drawable->getInterpolatedTurret(TURRET_MAIN, angle, pitch))
			std::snprintf(turret, sizeof(turret), " turret=%.4f prev_turret=%.4f cur_turret=%.4f",
				static_cast<double>(angle),
				static_cast<double>(pair->previous->turretAngle[0]),
				static_cast<double>(pair->current->turretAngle[0]));
		std::fprintf(stderr,
			"TEST interp frame=%u phase=%.3f id=%u x=%.3f y=%.3f z=%.3f prev_x=%.3f prev_y=%.3f cur_x=%.3f cur_y=%.3f no_previous=%d%s\n",
			TheGameLogic->getFrame(),
			static_cast<double>(phase),
			static_cast<unsigned>(id),
			static_cast<double>(blended[0][3]),
			static_cast<double>(blended[1][3]),
			static_cast<double>(blended[2][3]),
			static_cast<double>(pair->previous->transform[3]),
			static_cast<double>(pair->previous->transform[7]),
			static_cast<double>(pair->current->transform[3]),
			static_cast<double>(pair->current->transform[7]),
			pair->current->noPrevious ? 1 : 0,
			turret);
		return *remaining > 0;
	});
}

void pauseLogicForClientFrames(const RetailTestCommands::Context& ctx)
{
	auto remaining = std::make_shared<long>(std::strtol(ctx.argument, nullptr, 10));
	if (*remaining <= 0)
		return;
	TheGameLogic->setGamePaused(TRUE, FALSE, FALSE);
	std::fprintf(stderr, "TEST logic-pause frame=%u client_frames=%ld\n", ctx.frame, *remaining);
	RetailTestCommands::watchClientFrames([remaining]()
	{
		if (--*remaining > 0)
			return true;
		TheGameLogic->setGamePaused(FALSE, FALSE, FALSE);
		std::fprintf(stderr, "TEST logic-resume frame=%u\n", TheGameLogic->getFrame());
		return false;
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
	registerAction("interp-probe", probeInterpolation);
	registerAction("logic-pause", pauseLogicForClientFrames);
#endif
}
}
