#include <gtest/gtest.h>

#include "GameLogic/MeleeApproachRules.h"

TEST(MeleeApproachRulesTest, KeepsMomentumOnlyTowardTheVictim)
{
	EXPECT_TRUE(MeleeApproachRules::facesApproach(1.0f));
	EXPECT_FALSE(MeleeApproachRules::facesApproach(0.0f));
	EXPECT_FALSE(MeleeApproachRules::facesApproach(-1.0f));
}

TEST(MeleeApproachRulesTest, ContactTurnUsesTheWeaponToleranceWithAnAngularFloor)
{
	EXPECT_FALSE(MeleeApproachRules::needsContactTurn(0.034f, 0.0f));
	EXPECT_TRUE(MeleeApproachRules::needsContactTurn(0.035f, 0.0f));
	EXPECT_TRUE(MeleeApproachRules::needsContactTurn(-0.035f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::needsContactTurn(-0.5f, 1.0f));
	EXPECT_TRUE(MeleeApproachRules::needsContactTurn(1.0f, 1.0f));
}

TEST(MeleeApproachRulesTest, DirectApproachRequiresBothFacingAndTravelWithinContactTolerance)
{
	EXPECT_TRUE(MeleeApproachRules::isDirectApproach(0.0f, 0.0f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::isDirectApproach(0.011f, -0.289f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::isDirectApproach(-0.035f, 0.0f, 0.0f));
	EXPECT_TRUE(MeleeApproachRules::isDirectApproach(0.04f, -0.04f, 0.05f));
}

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
