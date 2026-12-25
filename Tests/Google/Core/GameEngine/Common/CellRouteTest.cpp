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

TEST(CellRoute, MakesAHordePayForTheCellsOfAStandingOwnHorde)
{
	expectRoutedPath(standingOwnHorde);
}

TEST(CellRoute, ChargesEightForEachStandingOwnHordeCellInAHordesBody)
{
	Lane lane = inBlockWest;
	lane.own = {{199, 199, 200, 199}};
	const Map map(lane);
	const auto cost = [&](bool horde) {
		return CellRoute::stepCost(map, {{1, true}, horde}, nullptr, {202, 200}, {201, 200}, lane.end, true);
	};
	EXPECT_EQ(cost(true), 18);
	EXPECT_EQ(cost(false), 10);
}

TEST(CellRoute, StopsASingleUnitsWalkOnAnEnemy)
{
	expectRoutedPath(standingEnemySingle);
}

TEST(CellRoute, ShutsAHordeOutOfCellsItsBodyWouldShareWithAnEnemy)
{
	expectRoutedPath(standingEnemyHorde);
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

TEST(CellRoute, CountsTheCellsAFailedSearchLookedAt)
{
	Lane lane = inBlockWest;
	lane.solid = {{190, 190, 210, 190}, {190, 210, 210, 210}, {190, 191, 190, 209}, {210, 191, 210, 209}};
	const Map map(lane);
	CellRoute::Search search;
	EXPECT_TRUE(search.find(map, {lane.body, lane.horde}, {205, 205}, {220, 220}, {}).empty());
	int listed = 0;
	for (int y = 0; y < map.height(); ++y)
		for (int x = 0; x < map.width(); ++x)
			listed += search.costOf({x, y}) >= 0;
	EXPECT_EQ(search.looked(), listed);
	EXPECT_EQ(listed, 19 * 19);
}
