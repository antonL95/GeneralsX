#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>

#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RetailSpawnFootprint.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
void createBuilt(const RetailTestCommands::Context& ctx)
{
	const ThingTemplate* what = TheThingFactory->findTemplate(ctx.targetName, FALSE);
	float x = 0.0f;
	float y = 0.0f;
	float angle = 0.0f;
	if (!what || !ctx.player || std::sscanf(ctx.argument, "%f,%f,%f", &x, &y, &angle) < 2)
	{
		std::fprintf(stderr, "TEST frame %u: cannot create %s for %.*s\n", ctx.frame, ctx.targetName,
			static_cast<int>(ctx.playerName.size()), ctx.playerName.data());
		return;
	}
	Object* obj = TheThingFactory->newObject(what, ctx.player->getDefaultTeam());
	Coord3D pos;
	pos.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
	obj->setPosition(&pos);
	obj->setOrientation(angle * PI / 180.0f);
	if (needsRetailSpawnFootprint(*obj))
		TheAI->pathfinder()->addObjectToPathfindMap(obj);
	std::fprintf(stderr, "TEST frame %u: create %s for %.*s id=%u at (%.1f, %.1f)\n", ctx.frame, ctx.targetName,
		static_cast<int>(ctx.playerName.size()), ctx.playerName.data(), static_cast<unsigned>(obj->getID()), x, y);
	for (BehaviorModule** module = obj->getBehaviorModules(); *module; ++module)
		if (CreateModuleInterface* create = (*module)->getCreate())
			create->onBuildComplete();
}
}

namespace RetailTestCommands
{
void registerRetailCreateBuiltTestCommands()
{
	registerAction("create-built", createBuilt);
}
}
