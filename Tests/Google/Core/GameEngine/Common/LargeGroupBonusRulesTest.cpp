#include "GameLogic/LargeGroupBonusRules.h"

#include <gtest/gtest.h>

using namespace LargeGroupBonusRules;

TEST(LargeGroupBonusRulesTest, AHordeCountsUpToTheEdgeOfItsOwnCircle)
{
	EXPECT_TRUE(countsHorde(202.9f, 60.0f, 200.0f));
	EXPECT_TRUE(countsHorde(221.1f, 60.0f, 200.0f));
	EXPECT_FALSE(countsHorde(260.0f, 54.0f, 200.0f));
	EXPECT_TRUE(countsHorde(10.0f, 60.0f, 15.0f));
	EXPECT_TRUE(countsHorde(15.2f, 1.0f, 15.0f));
	EXPECT_FALSE(countsHorde(16.1f, 1.0f, 15.0f));
}

TEST(LargeGroupBonusRulesTest, RubOffReachesFromCentreToCentre)
{
	const Neighbour same{true, true, true, true};
	EXPECT_TRUE(rubsOff(199.8f, 200.0f, same));
	EXPECT_FALSE(rubsOff(200.3f, 200.0f, same));
}

TEST(LargeGroupBonusRulesTest, ADifferentBonusRubsOffOnlyFromCountedMembers)
{
	EXPECT_TRUE(rubsOff(100.0f, 200.0f, {true, false, false, true}));
	EXPECT_FALSE(rubsOff(100.0f, 200.0f, {false, false, false, true}));
	EXPECT_FALSE(rubsOff(100.0f, 200.0f, {true, false, false, false}));
}

TEST(LargeGroupBonusRulesTest, ALowerTierOfTheSameBonusDoesNotRubOffAHigherOne)
{
	EXPECT_FALSE(rubsOff(100.0f, 200.0f, {true, true, false, true}));
}
