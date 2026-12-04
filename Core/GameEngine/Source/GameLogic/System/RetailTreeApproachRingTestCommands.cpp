#include "PreRTS.h"

#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS

#include <cstdio>

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/WorkerAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/PathfindCell.h"

namespace
{
void checkTreeApproachRing(const RetailTestCommands::Context& ctx)
{
	Object* walker = ctx.requireObject(true);
	AIUpdateInterface* ai = walker ? walker->getAI() : nullptr;
	if (!ai)
		return;

	Pathfinder* pathfinder = TheAI->pathfinder();
	Coord3D candidate = ctx.groundLocation();
	ICoord2D origin;
	if (pathfinder->worldToCell(&candidate, &origin))
		return;
	PathfindCell* center = pathfinder->getCell(LAYER_GROUND, origin.x, origin.y);
	PathfindCell* east = pathfinder->getCell(LAYER_GROUND, origin.x + 1, origin.y);
	if (!center || !east || center->getType() != PathfindCell::CELL_CLEAR || east->getType() != PathfindCell::CELL_CLEAR)
		return;

	center->setType(PathfindCell::CELL_CLIFF);
	east->setType(PathfindCell::CELL_CLIFF);
	const Bool accepted = WorkerAIUpdate::acceptsToppledApproach(walker, ai->getLocomotorSet(), candidate);
	center->setType(PathfindCell::CELL_CLEAR);
	east->setType(PathfindCell::CELL_CLEAR);

	ICoord2D chosen;
	pathfinder->worldToCell(&candidate, &chosen);
	std::fprintf(stderr, "TEST tree-approach-ring frame=%u accepted=%d cell-offset=%d,%d\n",
		ctx.frame, accepted, chosen.x - origin.x, chosen.y - origin.y);
}
}

#endif

namespace RetailTestCommands
{
void registerRetailTreeApproachRingTestCommands()
{
#if !RTS_GENERALS
	registerAction("tree-approach-ring", checkTreeApproachRing);
#endif
}
}
