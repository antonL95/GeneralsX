#include <gtest/gtest.h>
#include "GameLogic/HordeMelee.h"

TEST(HordeMeleeTest, StraightApproachIncludesSingleGroundUnits)
{
	EXPECT_TRUE(HordeMelee::straightTarget(false, true, true));
	EXPECT_TRUE(HordeMelee::straightTarget(true, true, true));
	EXPECT_FALSE(HordeMelee::straightTarget(false, false, true));
	EXPECT_FALSE(HordeMelee::straightTarget(false, true, false));
}
