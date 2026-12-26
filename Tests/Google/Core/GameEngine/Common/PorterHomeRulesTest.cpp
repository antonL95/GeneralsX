#include <gtest/gtest.h>

#include "GameLogic/PorterHomeRules.h"

TEST(PorterHomeRules, AComputerPorterFarFromItsKeepWithAnEnemyNearGoesHome)
{
	const auto goal = PorterHomeRules::goal({400.0f, 1800.0f}, {3500.0f, 3500.0f}, 3535.5338f, false, true);
	ASSERT_TRUE(goal);
	const float x = 3500.0f - goal->x;
	const float y = 3500.0f - goal->y;
	EXPECT_NEAR(x * x + y * y, 200.0f * 200.0f, 1.0f);
	EXPECT_NEAR(x / y, 3100.0f / 1700.0f, 0.001f);
}

TEST(PorterHomeRules, TheKeepDistanceIsTheLimit)
{
	EXPECT_FALSE(PorterHomeRules::goal({250.0f, 0.0f}, {0.0f, 0.0f}, 250.0f, false, true));
	EXPECT_TRUE(PorterHomeRules::goal({251.0f, 0.0f}, {0.0f, 0.0f}, 251.0f, false, true));
}

TEST(PorterHomeRules, NoEnemyOrAHumanOwnerStays)
{
	EXPECT_FALSE(PorterHomeRules::goal({900.0f, 0.0f}, {0.0f, 0.0f}, 900.0f, false, false));
	EXPECT_FALSE(PorterHomeRules::goal({900.0f, 0.0f}, {0.0f, 0.0f}, 900.0f, true, true));
}
