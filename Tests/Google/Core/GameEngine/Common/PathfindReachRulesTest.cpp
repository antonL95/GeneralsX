#include <gtest/gtest.h>

#include "GameLogic/PathfindReachRules.h"

namespace
{
using namespace PathfindReachRules;

TEST(PathfindReachRulesTest, PathDiameterOnlyOverridesPositiveValues)
{
	const auto side = [](float radius, float diameter, int cap = 2) {
		const auto shape = footprint(radius, diameter, 10.0f, cap);
		return 2 * shape.radius + int(shape.centered);
	};
	EXPECT_EQ(3, side(17.6f, 0));
	EXPECT_EQ(3, side(17.6f, -1));
	EXPECT_EQ(2, side(8, 0));
	EXPECT_EQ(2, side(8, 25));
	EXPECT_EQ(2, side(17.6f, 25));
	EXPECT_EQ(4, side(8, 40));
	EXPECT_EQ(5, side(8, 80));
	EXPECT_EQ(3, side(8, 40, 1));
	EXPECT_EQ(1, side(5, 0));
	EXPECT_EQ(2, side(5.1f, 0));
	EXPECT_EQ(1, side(0, 0));
}

TEST(PathfindReachRulesTest, GreatGoblinLeavesRoomForFollowingDestinations)
{
	const auto path = footprint(17.6f, 25, 10.f, 2);
	const auto victim = footprint(17.6f, 0, 10.f, 2);
	EXPECT_EQ(1, path.radius);
	EXPECT_FALSE(path.centered);
	EXPECT_EQ(1, victim.radius);
	EXPECT_TRUE(victim.centered);
	const auto snap = [](int cell, bool centered) {
		return (cell + (centered ? 0.5f : 0.05f)) * 10.f;
	};
	EXPECT_FLOAT_EQ(1400.5f, snap(140, path.centered));
	EXPECT_FLOAT_EQ(3650.5f, snap(365, path.centered));
	EXPECT_FLOAT_EQ(1405.f, snap(140, victim.centered));
	EXPECT_FLOAT_EQ(3655.f, snap(365, victim.centered));
	const auto overlap = [](auto shape, float x, float y, bool centered) {
		const int cx = static_cast<int>(x / 10.f + (centered ? 0.f : 0.5f));
		const int cy = static_cast<int>(y / 10.f + (centered ? 0.f : 0.5f));
		int count = 0;
		for (int j = -shape.radius; j < shape.radius + shape.centered; ++j)
			for (int i = -shape.radius; i < shape.radius + shape.centered; ++i)
				if (140 + i >= cx - 1 && 140 + i < cx + 1 + centered &&
					365 + j >= cy - 1 && 365 + j < cy + 1 + centered)
					++count;
		return count;
	};
	EXPECT_EQ(3, overlap(victim, 1425.f, 3655.f, true));
	EXPECT_EQ(2, overlap(victim, 1420.5f, 3650.5f, false));
	EXPECT_EQ(1, overlap(victim, 1385.f, 3675.f, true));
	EXPECT_EQ(0, overlap(path, 1425.f, 3655.f, true));
	EXPECT_EQ(0, overlap(path, 1420.5f, 3650.5f, false));
	EXPECT_EQ(0, overlap(path, 1385.f, 3675.f, true));
}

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
