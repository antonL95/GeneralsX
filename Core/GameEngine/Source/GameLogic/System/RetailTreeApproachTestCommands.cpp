#include "PreRTS.h"

#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS

#include <cstdio>

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/WorkerAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
constexpr Real TREE_SEARCH_RADIUS = 600.0f;
constexpr Real TOPPLE_SOURCE_OFFSET = 10.0f;
constexpr Real APPROACH_SCALE_LIMIT = 5.0f;

Bool findTree(const RetailTestCommands::Context& ctx, Coord3D& tree)
{
	return TheTerrainLogic->findNearestHarvestTree(ctx.position, TREE_SEARCH_RADIUS, {}, tree);
}

void handleTreeApproach(const RetailTestCommands::Context& ctx)
{
	Coord3D tree;
	const Bool found = findTree(ctx, tree);
	if (ctx.action == "tree-approach-topple")
	{
		if (found)
		{
			Coord3D source = tree;
			source.x -= TOPPLE_SOURCE_OFFSET;
			source.y -= TOPPLE_SOURCE_OFFSET;
			TheTerrainLogic->toppleMapTree(tree, source);
		}
		std::fprintf(stderr, "TEST tree-approach topple frame=%u found=%d tree=%.0f,%.0f\n", ctx.frame, found,
			found ? tree.x : 0.0f, found ? tree.y : 0.0f);
		return;
	}
	if (ctx.action == "tree-approach-fall")
	{
		Coord2D fall = {0.0f, 0.0f};
		const Bool known = found && TheTerrainLogic->getMapTreeFallDirection(tree, fall);
		std::fprintf(stderr, "TEST tree-approach fall frame=%u toppled=%d known=%d fall=%.3f,%.3f\n", ctx.frame,
			found && TheTerrainLogic->isMapTreeToppled(tree), known, fall.x, fall.y);
		return;
	}
	Object* walker = ctx.requireObject(true);
	AIUpdateInterface* ai = walker ? walker->getAI() : nullptr;
	if (ctx.action == "tree-approach-candidate")
	{
		if (!ai)
			return;
		Coord3D candidate = ctx.groundLocation();
		const Bool wall = TheAI->pathfinder()->isPointOnWall(&candidate);
		if (wall)
			candidate.z = TheAI->pathfinder()->getWallHeightAt(candidate);
		Coord3D adjusted = candidate;
		const Bool adjustable = TheAI->pathfinder()->adjustDestination(walker, ai->getLocomotorSet(), &adjusted);
		std::fprintf(stderr, "TEST tree-approach candidate frame=%u wall=%d adjusted=%d accepted=%d\n", ctx.frame, wall,
			adjustable, WorkerAIUpdate::acceptsToppledApproach(walker, ai->getLocomotorSet(), candidate));
		return;
	}
	if (!found || !ai)
		return;
	Coord2D fall = {0.0f, 0.0f};
	TheTerrainLogic->getMapTreeFallDirection(tree, fall);
	Int rejected = 0;
	Coord3D approach = WorkerAIUpdate::retailHarvestApproach(walker, ai->getLocomotorSet(), tree, &rejected);
	const Real dx = approach.x - tree.x;
	const Real dy = approach.y - tree.y;
	const Real limit = APPROACH_SCALE_LIMIT * fall.length() + PATHFIND_CELL_SIZE_F;
	if (ctx.action == "tree-approach-wallpoint")
	{
		std::fprintf(stderr, "TEST tree-approach wallpoint frame=%u moved=%d rejected=%d onwall=%d\n", ctx.frame,
			dx != 0.0f || dy != 0.0f, rejected, TheAI->pathfinder()->isPointOnWall(&approach));
		return;
	}
	std::fprintf(stderr, "TEST tree-approach point frame=%u moved=%d near=%d rejected=%d onwall=%d\n", ctx.frame,
		dx != 0.0f || dy != 0.0f, dx * dx + dy * dy <= limit * limit, rejected, TheAI->pathfinder()->isPointOnWall(&approach));
}
}

#endif

namespace RetailTestCommands
{
void registerRetailTreeApproachTestCommands()
{
#if !RTS_GENERALS
	registerPrefix("tree-approach-", handleTreeApproach);
#endif
}
}
