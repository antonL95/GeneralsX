#include "GameLogic/BlockRoute.h"
#include "GameLogic/CellRoute.h"
#include "RouteFixtures.h"

#include <gtest/gtest.h>

using namespace RouteFixtures;

namespace
{
void expectRouteAndPath(const Lane& lane)
{
	const Map map(lane);
	BlockRoute::Search blocks;
	CellRoute::Search cells;
	const auto& route = blocks.find(map, lane.start, lane.ordered, lane.end);
	EXPECT_EQ(route, lane.blocks);
	EXPECT_EQ(cells.find(map, {lane.body, lane.horde}, lane.start, lane.end, route), expand(lane.corners));
}
}

TEST(RouteLanes, CrossesACliffTopWithNoPinchedChargeBesideIt)
{
	expectRouteAndPath(cliffTopSingle);
}

TEST(RouteLanes, TakesAHordeRoundAHill)
{
	expectRouteAndPath(cliffHillHorde);
}

TEST(RouteLanes, CrossesAShallowFordStraight)
{
	expectRouteAndPath(fordSingle);
}
