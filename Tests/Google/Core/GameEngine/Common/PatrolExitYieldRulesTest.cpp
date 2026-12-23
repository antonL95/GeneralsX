#include <gtest/gtest.h>

#include "GameLogic/PatrolExitYieldRules.h"

namespace
{
using namespace PatrolExitYieldRules;

TEST(PatrolExitYieldRulesTest, DropsExitOnlyForSpawnedSingleSiblingOnExitPath)
{
	EXPECT_TRUE(shouldDropProductionExitOnYield(true, 93, 93, true, true, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(false, 93, 93, true, true, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 0, 0, true, true, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 93, 94, true, true, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 93, 93, false, true, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 93, 93, true, true, true, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 93, 93, true, true, false, true));
}

TEST(PatrolExitYieldRulesTest, CompletesYieldByDroppingExitOnceOrResumingMove)
{
	EXPECT_EQ(afterYieldCompletion(true, true, true, false), YieldCompletion::DropExitToIdle);
	EXPECT_EQ(afterYieldCompletion(true, false, true, false), YieldCompletion::ResumePrimary);
	EXPECT_EQ(afterYieldCompletion(true, false, false, true), YieldCompletion::ResumeMoveTo);
	EXPECT_EQ(afterYieldCompletion(false, true, true, false), YieldCompletion::ResumePrimary);
	EXPECT_EQ(afterYieldCompletion(true, true, false, true), YieldCompletion::ResumeMoveTo);
}

TEST(PatrolExitYieldRulesTest, DetectsSiblingOverlappingBirthOrExitLine)
{
	EXPECT_TRUE(isSiblingBlockingExitLine(2175.0f, 3100.0f, 2330.5f, 3100.5f, 2175.0f, 3100.0f, 10.0f));
	EXPECT_TRUE(isSiblingBlockingExitLine(2175.0f, 3100.0f, 2330.5f, 3100.5f, 2195.0f, 3100.0f, 10.0f));
	EXPECT_FALSE(isSiblingBlockingExitLine(2175.0f, 3100.0f, 2330.5f, 3100.5f, 2195.0f, 3125.0f, 10.0f));
	EXPECT_FALSE(isSiblingBlockingExitLine(2175.0f, 3100.0f, 2330.5f, 3100.5f, 2150.0f, 3100.0f, 10.0f));
	EXPECT_FALSE(isSiblingBlockingExitLine(2175.0f, 3100.0f, 2330.5f, 3100.5f, 2350.0f, 3100.5f, 10.0f));
}

TEST(PatrolExitYieldRulesTest, AsksPreviousSpawnSiblingOnlyWhenEligibleAndOutdoor)
{
	EXPECT_TRUE(shouldAskPreviousSpawnSibling(true, false, false, false, true, false, true, true, true, false, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, true, false, false, true, false, true, true, true, false, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, true, false, true, false, true, true, true, false, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, true, true, false, true, true, true, false, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, false, false, true, true, true, false, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, true, true, true, true, true, false, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, true, false, false, true, true, false, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, true, false, true, false, true, false, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, true, false, true, true, false, false, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, true, false, true, true, true, true, false, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, true, false, true, true, true, false, true, true, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, true, false, true, true, true, false, false, false, false, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, true, false, true, true, true, false, false, true, true, true));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(true, false, false, false, true, false, true, true, true, false, false, true, false, false));
}

TEST(PatrolExitYieldRulesTest, FollowersOfAMobileSpawnerKeepTheirExitPath)
{
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 93, 93, true, false, false, false));
	EXPECT_FALSE(shouldAskPreviousSpawnSibling(false, false, false, false, true, false, true, true, true, false, false, true, false, true));
}
}
