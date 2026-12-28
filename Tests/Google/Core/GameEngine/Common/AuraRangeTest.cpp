#include <gtest/gtest.h>

#include "GameLogic/AuraRange.h"

TEST(AuraRangeTest, AnAllyExactlyAtTheRangeGetsTheBonus)
{
	const auto reachesAt = [](float distance) { return AuraRange::reaches(200.0f, distance * distance); };
	EXPECT_TRUE(reachesAt(0.0f));
	EXPECT_TRUE(reachesAt(199.99f));
	EXPECT_TRUE(reachesAt(200.0f));
	EXPECT_FALSE(reachesAt(200.01f));
	EXPECT_FALSE(reachesAt(200.5617f));
}

TEST(AuraRangeTest, AnAuraWithoutRangeReachesNobody)
{
	EXPECT_FALSE(AuraRange::reaches(0.0f, 0.0f));
	EXPECT_FALSE(AuraRange::reaches(-5.0f, 0.0f));
}
