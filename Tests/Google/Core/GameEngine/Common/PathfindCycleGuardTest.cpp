#include <gtest/gtest.h>

#include "GameLogic/Pathfinder/PathfindCycleGuard.h"

TEST(PathfindCycleGuardTest, AllowsUpToLimit)
{
	PathfindCycleGuard g(3);
	EXPECT_TRUE(g.step());
	EXPECT_TRUE(g.step());
	EXPECT_TRUE(g.step());
	EXPECT_FALSE(g.step());
}

TEST(PathfindCycleGuardTest, StopsAtCapacity)
{
	PathfindCycleGuard g(30000);
	uint32_t n = 0;
	while (g.step())
		++n;
	EXPECT_EQ(n, 30000u);
}
