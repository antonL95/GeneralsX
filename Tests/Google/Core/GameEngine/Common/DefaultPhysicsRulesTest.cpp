#include <gtest/gtest.h>

#include "GameLogic/DefaultPhysicsRules.h"

namespace
{
using namespace DefaultPhysicsRules;

TEST(DefaultPhysicsRulesTest, MobileUnitsWithoutPhysicsGetOne)
{
	EXPECT_TRUE(needsDefaultPhysics(false, true, true, false));
	EXPECT_FALSE(needsDefaultPhysics(true, true, true, false));
	EXPECT_FALSE(needsDefaultPhysics(false, false, true, false));
	EXPECT_FALSE(needsDefaultPhysics(false, true, false, false));
	EXPECT_FALSE(needsDefaultPhysics(false, true, true, true));
}

TEST(DefaultPhysicsRulesTest, HoverOnlyHelpersStayWithoutPhysics)
{
	EXPECT_TRUE(movesOverGround(false, true));
	EXPECT_FALSE(movesOverGround(true, true));
	EXPECT_FALSE(movesOverGround(false, false));
}
}
