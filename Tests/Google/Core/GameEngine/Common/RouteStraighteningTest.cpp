#include "GameLogic/RouteStraightening.h"
#include "RouteFixtures.h"

#include <gtest/gtest.h>

using namespace RouteFixtures;

namespace
{
std::vector<RouteGrid::Cell> keptOf(const Lane& lane)
{
	const Map map(lane);
	std::vector<RouteGrid::Cell> kept;
	RouteStraightening::keptCells(map, {lane.body, lane.horde}, expand(lane.corners), kept);
	return kept;
}
}

TEST(RouteStraightening, KeepsTheLastCellBeforeALineHitsAWallOrPinchedCell)
{
	EXPECT_EQ(keptOf(straightSingle0), straightSingle0.kept);
	EXPECT_EQ(keptOf(straightSingle1), straightSingle1.kept);
}

TEST(RouteStraightening, LetsALargeBodyLineFailOnlyOnSolidCells)
{
	EXPECT_EQ(keptOf(straightHorde0), straightHorde0.kept);
	EXPECT_EQ(keptOf(straightHorde1), straightHorde1.kept);
}

TEST(RouteStraightening, BreaksASingleUnitsLineAtAStandingOwnHordeOnly)
{
	Lane lane = inBlockDiagonal;
	const std::vector<RouteGrid::Cell> path = expand(lane.corners);
	const RouteGrid::Cell middle = path[path.size() / 2];
	EXPECT_TRUE(keptOf(lane).empty());
	lane.own = {{middle.x, middle.y, middle.x, middle.y}};
	EXPECT_FALSE(keptOf(lane).empty());
	lane.horde = true;
	lane.body = {1, true};
	EXPECT_TRUE(keptOf(lane).empty());
}

TEST(RouteStraightening, BreaksAHordeLineWhereItsBodyTouchesAStandingEnemy)
{
	const Lane lane = {{1, true}, true, {170, 200}, {250, 200}, {248, 200},
		{},
		{},
		{},
		{{210, 200, 211, 201}},
		{},
		{{170, 200}, {208, 200}, {208, 199}, {209, 198}, {246, 198}, {248, 200}},
		{}};
	const std::vector<RouteGrid::Cell> original = {{222, 198}};
	EXPECT_EQ(keptOf(lane), original);
}
