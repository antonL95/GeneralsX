#include <gtest/gtest.h>

#include "GameLogic/MapObjectLoadRules.h"

namespace
{
using MapObjectLoadRules::usesOriginalOwnerInFirstPass;

TEST(MapObjectLoadRulesTest, BridgeOnlyStaysNeutral)
{
	EXPECT_FALSE(usesOriginalOwnerInFirstPass(true, false, true, "teamPlayer_2"));
	EXPECT_FALSE(usesOriginalOwnerInFirstPass(true, false, false, ""));
}

TEST(MapObjectLoadRulesTest, WallOnlyPreservesAuthoredOwner)
{
	EXPECT_TRUE(usesOriginalOwnerInFirstPass(false, true, true, "teamPlayer_2"));
	EXPECT_TRUE(usesOriginalOwnerInFirstPass(false, true, true, "PlyrNeutral"));
}

TEST(MapObjectLoadRulesTest, BothBridgeAndWallBitsKeepNeutralBridge)
{
	EXPECT_FALSE(usesOriginalOwnerInFirstPass(true, true, true, "teamPlayer_2"));
}

TEST(MapObjectLoadRulesTest, OrdinaryObjectIsNotHandledByFirstPassOwnerRule)
{
	EXPECT_FALSE(usesOriginalOwnerInFirstPass(false, false, true, "teamPlayer_2"));
}

TEST(MapObjectLoadRulesTest, UnauthoredOrEmptyOwnerWallRemainsNeutral)
{
	EXPECT_FALSE(usesOriginalOwnerInFirstPass(false, true, false, "teamPlayer_2"));
	EXPECT_FALSE(usesOriginalOwnerInFirstPass(false, true, true, ""));
}
}
