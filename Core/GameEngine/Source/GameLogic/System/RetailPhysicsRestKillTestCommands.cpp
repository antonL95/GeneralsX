#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <cstdlib>

#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
void dropObject(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	const ThingTemplate* type = TheThingFactory->findTemplate(AsciiString(ctx.targetName), FALSE);
	if (!player || !type || !ctx.hasPosition)
		return;
	Object* object = TheThingFactory->newObject(type, player->getDefaultTeam());
	if (!object)
		return;
	Coord3D point = ctx.groundLocation();
	point.z += static_cast<Real>(std::atof(ctx.argument));
	object->setPosition(&point);
	std::fprintf(stderr, "RESTKILL drop frame=%u template=%s height=%s\n", ctx.frame, ctx.targetName, ctx.argument);
}

void reportObject(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.findObject(false);
	const Coord3D* pos = object ? object->getPosition() : nullptr;
	const Real height = pos ? pos->z - TheTerrainLogic->getGroundHeight(pos->x, pos->y) : 0.0f;
	std::fprintf(stderr, "RESTKILL state frame=%u template=%s ordinal=%d exists=%d dead=%d height=%.0f\n", ctx.frame,
		ctx.targetName, ctx.ordinal, object != nullptr, object && object->isEffectivelyDead(), height);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailPhysicsRestKillTestCommands()
{
#if !RTS_GENERALS
	registerAction("restkill-drop", dropObject);
	registerAction("restkill-state", reportObject);
#endif
}
}
