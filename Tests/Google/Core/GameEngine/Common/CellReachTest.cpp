#include <gtest/gtest.h>

#include "GameLogic/CellReach.h"

using CellReach::Footprint;

TEST(CellReachTest, ThreeCellAttackerAgainstTwoCellTarget)
{
	const Footprint original{150, 310, 1, false};
	const Footprint shifted{151, 310, 1, false};
	const Footprint before{154, 310, 1, true};
	const Footprint after{155, 310, 1, true};
	EXPECT_TRUE(before.within(original, 2));
	EXPECT_FALSE(after.within(original, 2));
	EXPECT_TRUE(after.within(shifted, 2));
	EXPECT_FALSE(before.within(original, 1));
	EXPECT_TRUE(original.within(before, 2));
	EXPECT_FALSE(original.within(after, 2));
}

TEST(CellReachTest, BothAxesMustClearOnEitherSide)
{
	const Footprint target{150, 310, 1, false};
	EXPECT_TRUE(target.within({154, 314, 1, true}, 2));
	EXPECT_FALSE(target.within({154, 315, 1, true}, 2));
	EXPECT_TRUE(target.within({145, 305, 1, true}, 2));
	EXPECT_FALSE(target.within({144, 305, 1, true}, 2));
	EXPECT_FALSE(target.within({145, 304, 1, true}, 2));
}
