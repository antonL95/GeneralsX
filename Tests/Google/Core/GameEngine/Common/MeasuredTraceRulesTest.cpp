#include "GameLogic/MeasuredTraceRules.h"

#include <gtest/gtest.h>

using namespace MeasuredTraceRules;

TEST(MeasuredTraceRules, LivingUnitWinsOverANearerDyingOne)
{
	EXPECT_TRUE(isBetterMatch({10.0f, false}, {0.0f, true}));
	EXPECT_FALSE(isBetterMatch({0.0f, true}, {10.0f, false}));
}

TEST(MeasuredTraceRules, NearerUnitWinsAmongEquals)
{
	EXPECT_TRUE(isBetterMatch({1.0f, false}, {2.0f, false}));
	EXPECT_FALSE(isBetterMatch({2.0f, false}, {2.0f, false}));
	EXPECT_TRUE(isBetterMatch({1.0f, true}, {2.0f, true}));
}

TEST(MeasuredTraceRules, OnlyASceneThatAsksFollowsADyingUnit)
{
	EXPECT_TRUE(isTracked(false, true, true));
	EXPECT_FALSE(isTracked(false, true, false));
	EXPECT_TRUE(isTracked(false, false, false));
	EXPECT_FALSE(isTracked(true, true, true));
}
