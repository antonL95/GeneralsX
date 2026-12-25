#include "GameLogic/CellRoute.h"
#include "GameLogic/RouteStraightening.h"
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

Lane serpentine()
{
	constexpr int last = Map::Size - 1;
	Lane lane{};
	lane.body = {1, false};
	lane.pinched = {{0, 0, last, last}};
	for (int wall = 1; wall < last; wall += 2)
	{
		const bool openEast = wall % 4 == 1;
		lane.solid.push_back({openEast ? 0 : 1, wall, openEast ? last - 1 : last, wall});
	}
	return lane;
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

TEST(CellRoute, FindsAnEndShortOfTheSearchLimit)
{
	const Map map(serpentine());
	CellRoute::Search search;
	const auto& path = search.find(map, {{1, false}, false}, {0, 0}, {150, 80}, {});
	ASSERT_FALSE(path.empty());
	EXPECT_EQ(path.back(), (RouteGrid::Cell{150, 80}));
}

TEST(CellRoute, GivesUpOnAnEndPastTheSearchLimit)
{
	const Map map(serpentine());
	CellRoute::Search search;
	const auto& path = search.find(map, {{1, false}, false}, {0, 0}, {170, 80}, {});
	EXPECT_TRUE(path.empty() || path.back() != (RouteGrid::Cell{170, 80}));
}

TEST(CellRoute, GivesAHordeThatGaveUpTheStraightWayToTheLastCellItsBodyFits)
{
	Lane lane{};
	lane.body = {1, true};
	lane.enemy = {{212, 0, 222, Map::Size - 1}};
	const Map map(lane);
	CellRoute::Search search;
	const std::vector<RouteGrid::Cell> corners = {{100, 138}, {210, 138}};
	EXPECT_EQ(search.find(map, {lane.body, true}, {100, 138}, {230, 138}, {}), expand(corners));
}

TEST(CellRoute, StraightensTheWayOfAHordeThatStartsAgainstAnEnemy)
{
	Lane lane{};
	lane.body = {1, true};
	lane.enemy = {{99, 99, 99, 101}};
	const Map map(lane);
	std::vector<RouteGrid::Cell> kept;
	RouteStraightening::keptCells(map, {lane.body, true}, expand({{100, 100}, {110, 100}}), kept);
	EXPECT_EQ(kept, std::vector<RouteGrid::Cell>{});
}

TEST(CellRoute, KeepsTheStraightWayOfAGivenUpSearchOutOfAClosedCorner)
{
	Lane lane{};
	lane.body = {1, false};
	lane.solid = {{111, 110, 111, 110}, {110, 111, 110, 111}, {128, 128, 132, 128}, {128, 132, 132, 132},
		{128, 129, 128, 131}, {132, 129, 132, 131}};
	const Map map(lane);
	CellRoute::Search search;
	const auto& path = search.find(map, {lane.body, false}, {100, 100}, {130, 130}, {});
	ASSERT_TRUE(search.gaveUp());
	EXPECT_EQ(path, expand({{100, 100}, {110, 110}}));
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
