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
}
