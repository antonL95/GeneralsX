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

TEST(BlockRoute, FiringCellSearchStopsAtItsBudgetWhenTheEntryIsWalledIn)
{
	Lane sealed{};
	for (int y = 20; y < Map::Size; y += 24)
		for (int x = 20; x < Map::Size; x += 24)
			sealed.solid.push_back({x, y, x + 3, y + 3});
	sealed.solid.push_back({208, 208, 223, 208});
	sealed.solid.push_back({208, 223, 223, 223});
	sealed.solid.push_back({208, 208, 208, 223});
	sealed.solid.push_back({223, 208, 223, 223});
	const Map map(sealed);
	const RouteGrid::Cell start{230, 215};
	const RouteGrid::Cell entry{215, 215};
	BlockRoute::Search open;
	BlockRoute::Search limited;
	const auto wanted = open.find(map, start, entry, entry);
	EXPECT_EQ(limited.find(map, start, entry, entry, BlockRoute::kFiringCellPopLimit), wanted);
	EXPECT_GT(open.listed().size(), 1000u);
	EXPECT_LT(limited.listed().size(), open.listed().size());
}
