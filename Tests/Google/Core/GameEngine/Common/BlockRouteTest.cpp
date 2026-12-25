#include "GameLogic/BlockRoute.h"
#include "RouteFixtures.h"

#include <gtest/gtest.h>

using namespace RouteFixtures;

namespace
{
void expectBlocks(const Lane& lane)
{
	const Map map(lane);
	BlockRoute::Search search;
	EXPECT_EQ(search.find(map, lane.start, lane.ordered, lane.end), lane.blocks);
}
}

TEST(BlockRoute, CrossesFourBlocksOnOpenGround)
{
	expectBlocks(columnFifteen);
	expectBlocks(columnEleven);
}

TEST(BlockRoute, ListsBothHalvesOfACutBlock)
{
	expectBlocks(cutBlock);
}

TEST(BlockRoute, ExpandsEqualEntriesInTheOrderListed)
{
	expectBlocks(equalEntries);
}
