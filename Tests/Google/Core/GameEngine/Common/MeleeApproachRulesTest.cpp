#include <gtest/gtest.h>

#include "GameLogic/MeleeApproachRules.h"

TEST(MeleeApproachRulesTest, HandsOverOnlyStrictlyInsideTheThreshold)
{
	EXPECT_TRUE(MeleeApproachRules::shouldHandOver(58.0f * 58.0f, 68.0f));
	EXPECT_FALSE(MeleeApproachRules::shouldHandOver(68.0f * 68.0f, 68.0f));
	EXPECT_FALSE(MeleeApproachRules::shouldHandOver(75.0f * 75.0f, 68.0f));
}

TEST(MeleeApproachRulesTest, NoThresholdNeverHandsOver)
{
	EXPECT_FALSE(MeleeApproachRules::shouldHandOver(0.0f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::shouldHandOver(1.0f, -5.0f));
}
