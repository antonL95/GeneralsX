#include "PreRTS.h"

#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS

#include <cmath>
#include <cstdio>

#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/WorkerAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
constexpr Real TREE_SEARCH_RADIUS = 600.0f;
constexpr Real TOPPLE_SOURCE_OFFSET = 10.0f;
constexpr Real APPROACH_LIMIT = 5.0f + PATHFIND_CELL_SIZE_F;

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
		std::fprintf(stderr, "TEST tree-approach topple frame=%u found=%d\n", ctx.frame, found);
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
	if (!found || !ai)
		return;
	const Coord3D approach = WorkerAIUpdate::retailHarvestApproach(walker, ai->getLocomotorSet(), tree);
	const Real dx = approach.x - tree.x;
	const Real dy = approach.y - tree.y;
	std::fprintf(stderr, "TEST tree-approach point frame=%u moved=%d near=%d\n", ctx.frame, dx != 0.0f || dy != 0.0f,
		std::sqrt(dx * dx + dy * dy) <= APPROACH_LIMIT);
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
