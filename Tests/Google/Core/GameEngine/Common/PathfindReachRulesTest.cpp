#include <gtest/gtest.h>

#include "GameLogic/PathfindReachRules.h"

namespace
{
using namespace PathfindReachRules;

TEST(PathfindReachRulesTest, AcceptsOnlyNonObstaclePerimeterCells)
{
	EXPECT_FALSE(shouldAcceptPerimeterCell(true));
	EXPECT_TRUE(shouldAcceptPerimeterCell(false));
}

TEST(PathfindReachRulesTest, ProbesEightDirectionsIncludingDiagonals)
{
	const auto offsets = perimeterProbeOffsets(8);
	ASSERT_EQ(offsets.size(), 8u);
	EXPECT_EQ(offsets[0].dx, 8);
	EXPECT_EQ(offsets[0].dy, 0);
	EXPECT_EQ(offsets[4].dx, 8);
	EXPECT_EQ(offsets[4].dy, 8);
	EXPECT_EQ(offsets[7].dx, -8);
	EXPECT_EQ(offsets[7].dy, -8);

	int cardinalCount = 0;
	int diagonalCount = 0;
	for (const ProbeOffset& o : offsets)
	{
		if ((o.dx == 0) != (o.dy == 0))
			++cardinalCount;
		else if (o.dx != 0 && o.dy != 0)
			++diagonalCount;
	}
	EXPECT_EQ(cardinalCount, 4);
	EXPECT_EQ(diagonalCount, 4);
}
}
