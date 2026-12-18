#include <gtest/gtest.h>

#include "Common/EmotionFearRules.h"

using namespace EmotionFearRules;

TEST(EmotionFearRules, WithoutEmotionTrackerNeverFears)
{
	EXPECT_FALSE(radiatedFearApplied(false, false, true, false, 0, 1, 25, 0.0f));
	EXPECT_FALSE(radiatedFearApplied(false, true, true, false, 0, 1, 25, 0.0f));
}

TEST(EmotionFearRules, HeroTrackerWithoutFearNuggetNeverFears)
{
	EXPECT_FALSE(radiatedFearApplied(true, false, true, false, 0, 1, 25, 0.0f));
	EXPECT_FALSE(radiatedFearApplied(true, false, false, false, 0, 1, 25, 0.0f));
}

TEST(EmotionFearRules, HordeTrackerWithFearNuggetFearsAtRankOneAndResistsAtRankFive)
{
	EXPECT_TRUE(radiatedFearApplied(true, true, true, false, 0, 1, 25, 0.0f));
	EXPECT_FALSE(radiatedFearApplied(true, true, true, false, 0, 5, 25, 1.0f));
	EXPECT_EQ(scaledFearDuration(25, 0.0f), 25u);
	EXPECT_EQ(scaledFearDuration(25, 0.5f), 12u);
	EXPECT_EQ(scaledFearDuration(25, 1.0f), 0u);
}

TEST(EmotionFearRules, ImmuneToFearLevelBlocksFearSignalAtOrAboveRank)
{
	EXPECT_FALSE(veteranFearImmune(false, 0, 5));
	EXPECT_FALSE(veteranFearImmune(false, 2, 1));
	EXPECT_TRUE(veteranFearImmune(false, 2, 2));
	EXPECT_TRUE(veteranFearImmune(false, 2, 5));
	EXPECT_FALSE(veteranFearImmune(true, 2, 5));

	EXPECT_TRUE(radiatedFearApplied(true, true, true, false, 2, 1, 25, 0.0f));
	EXPECT_FALSE(radiatedFearApplied(true, true, true, false, 2, 2, 25, 0.0f));
	EXPECT_TRUE(radiatedFearApplied(true, true, false, false, 2, 2, 25, 0.0f));
	EXPECT_TRUE(fearSignalAllowed(true, true, false, 2, 5));
}
