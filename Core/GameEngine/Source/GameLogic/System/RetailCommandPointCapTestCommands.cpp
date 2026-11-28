#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <string_view>

#include "Common/CommandPointRules.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

namespace
{
void listCountedObjects(const Player* player, std::string_view playerName, UnsignedInt frame)
{
	for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != player || obj->isDestroyed() || obj->isEffectivelyDead())
			continue;
		if (obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->getStatusBits().test(OBJECT_STATUS_SOLD))
			continue;
		const ThingTemplate* tmpl = obj->getTemplate();
		const Int used = CommandPointRules::objectUsedCommandPoints(
			tmpl->getRotWKObjectData().commandPoints,
			tmpl->isKindOf(KINDOF_SELECTABLE) != FALSE,
			tmpl->isKindOf(KINDOF_STRUCTURE) != FALSE,
			tmpl->isKindOf(KINDOF_HORDE) != FALSE);
		if (used == 0)
			continue;
		const Coord3D* position = obj->getPosition();
		std::fprintf(stderr, "TEST command-points-object frame=%u player=%.*s id=%u template=%s used=%d x=%.0f y=%.0f\n",
			frame, static_cast<int>(playerName.size()), playerName.data(), static_cast<unsigned>(obj->getID()),
			tmpl->getName().str(), used, position->x, position->y);
	}
}

void reportCap(const RetailTestCommands::Context& ctx)
{
	const Player* player = ctx.findPlayer();
	if (!player)
		return;
	Int maximum = 0;
	const Int total = player->getCommandPointsTotal(&maximum);
	std::fprintf(stderr, "TEST command-points frame=%u player=%.*s used=%d total=%d maximum=%d\n",
		ctx.frame, static_cast<int>(ctx.playerName.size()), ctx.playerName.data(),
		player->getCommandPointsUsed(), total, maximum);
	if (std::string_view(ctx.argument) == "objects")
		listCountedObjects(player, ctx.playerName, ctx.frame);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailCommandPointCapTestCommands()
{
#if !RTS_GENERALS
	registerAction("cp-cap", reportCap);
#endif
}
}
