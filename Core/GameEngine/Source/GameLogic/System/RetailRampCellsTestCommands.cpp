#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>
#include <string>
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Object.h"

namespace
{
void probeCells(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject(FALSE);
	if (!object)
		return;
	ICoord2D center;
	const Bool outside = TheAI->pathfinder()->worldToCell(object->getPosition(), &center);
	UnsignedInt hash = 2166136261u;
	const auto mix = [&hash](UnsignedInt value)
	{
		for (Int i = 0; i < 4; ++i)
		{
			hash ^= (value >> (i * 8)) & 0xFF;
			hash *= 16777619u;
		}
	};
	Int marked = 0, obstacles = 0, own = 0;
	std::string list;
	for (Int x = center.x - 15; x <= center.x + 15; ++x)
		for (Int y = center.y - 15; y <= center.y + 15; ++y)
		{
			const PathfindCell* cell = TheAI->pathfinder()->getCell(LAYER_GROUND, x, y);
			if (!cell)
				continue;
			const PathfindCell::CellType type = cell->getType();
			mix(static_cast<UnsignedInt>(type));
			mix(type != PathfindCell::CELL_OBSTACLE ? 0u : cell->isSoleObstacle(object->getID()) ? 1u : 2u);
			mix(cell->getPinched() ? 1u : 0u);
			if (type == PathfindCell::CELL_BRIDGE_IMPASSABLE)
			{
				++marked;
				list += " " + std::to_string(x - center.x) + "," + std::to_string(y - center.y);
			}
			if (type == PathfindCell::CELL_OBSTACLE)
				++obstacles;
			if (cell->isSoleObstacle(object->getID()))
				++own;
		}
	std::fprintf(stderr, "TEST ramp-cells frame=%u name=%s marked=%d obstacles=%d own=%d hash=%08X\n",
		ctx.frame, ctx.targetName, marked, obstacles, own, hash);
	if (ctx.argument && *ctx.argument)
		std::fprintf(stderr, "TEST ramp-cells-center frame=%u name=%s cell=%d,%d outside=%d extent=%d,%d\n", ctx.frame, ctx.targetName,
			center.x, center.y, outside, TheAI->pathfinder()->getExtent()->x, TheAI->pathfinder()->getExtent()->y);
	if (ctx.argument && *ctx.argument)
		std::fprintf(stderr, "TEST ramp-cells-marked frame=%u name=%s%s\n", ctx.frame, ctx.targetName, list.c_str());
}
}
#endif

namespace RetailTestCommands
{
void registerRetailRampCellsTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("ramp-cells", probeCells);
#endif
}
}
