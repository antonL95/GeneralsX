#include "GameLogic/CellRoute.h"
#include "RouteFixtures.h"

#include <gtest/gtest.h>

using namespace RouteFixtures;

namespace
{
void expectPath(const Lane& lane)
{
	const Map map(lane);
	CellRoute::Search search;
	EXPECT_EQ(search.find(map, {lane.body, lane.horde}, lane.start, lane.end, {}), expand(lane.corners));
}

void expectRoutedPath(const Lane& lane)
{
	const Map map(lane);
	CellRoute::Search search;
	EXPECT_EQ(search.find(map, {lane.body, lane.horde}, lane.start, lane.end, lane.blocks), expand(lane.corners));
}
}

namespace RouteGrid
{
void PrintTo(const Cell& cell, std::ostream* out)
{
	*out << cell.x << ',' << cell.y;
}
}

TEST(CellRoute, IsDrawnAlongTheBlocksOfItsRoute)
{
	expectRoutedPath(blockTerm);
}

TEST(CellRoute, TakesTheLaterNumberOfABlockEnteredTwice)
{
	expectRoutedPath(blockTwice);
}

TEST(CellRoute, GoesRoundACutBlock)
{
	expectRoutedPath(cutBlock);
}

TEST(CellRoute, WalksWestWithoutARoute)
{
	expectPath(inBlockWest);
}

TEST(CellRoute, RefusesAWalkThroughAListedCell)
{
	expectPath(inBlockSouthWest);
}

TEST(CellRoute, AlternatesDiagonalsTowardsTheEnd)
{
	expectPath(inBlockDiagonal);
}

TEST(CellRoute, CostsEveryRecordedStepOfAWallLane)
{
	const Map map(stepLane);
	const CellRoute::Mover mover{stepLane.body, stepLane.horde};
	for (const Step& step : recordedSteps)
		EXPECT_EQ(CellRoute::stepCost(map, mover, step.turned ? &step.before : nullptr, step.from, step.to, stepLane.end,
					  step.onRoute),
			step.cost)
			<< step.from.x << ',' << step.from.y << " to " << step.to.x << ',' << step.to.y;
}
